#include "ChatOutbox.h"
#include "db/DbConnectionPool.h"

#if __has_include(<rabbitmq-c/amqp.h>)
#include <rabbitmq-c/amqp.h>
#include <rabbitmq-c/framing.h>
#include <rabbitmq-c/tcp_socket.h>
#else
#include <amqp.h>
#include <amqp_framing.h>
#include <amqp_tcp_socket.h>
#endif
#include <cppconn/resultset.h>
#include <muduo/base/Logging.h>

#include <charconv>
#include <chrono>
#include <cstdint>
#include <optional>
#include <stdexcept>

namespace http::queue
{
namespace
{
using namespace std::chrono_literals;

void require(amqp_rpc_reply_t reply)
{
    if (reply.reply_type != AMQP_RESPONSE_NORMAL)
    {
        throw std::runtime_error("AMQP RPC failed");
    }
}

void require(int status)
{
    if (status != AMQP_STATUS_OK)
    {
        throw std::runtime_error("AMQP transfer failed");
    }
}

struct Disconnect
{
    void operator()(amqp_connection_state_t state) const noexcept
    {
        amqp_destroy_connection(state);
    }
};

class Broker
{
public:
    explicit Broker(const Config &config)
        : state_(amqp_new_connection()),
          queueName_(config.queue),
          queue_(amqp_cstring_bytes(queueName_.c_str()))
    {
        if (!state_)
        {
            throw std::bad_alloc();
        }
        auto *socket = amqp_tcp_socket_new(state_.get());
        if (!socket)
        {
            throw std::bad_alloc();
        }
        const timeval timeout{2, 0};
        require(amqp_set_handshake_timeout(state_.get(), &timeout));
        require(amqp_set_rpc_timeout(state_.get(), &timeout));
        require(amqp_socket_open_noblock(socket, config.host.c_str(), config.port, &timeout));
        require(amqp_login(
            state_.get(),
            config.virtualHost.c_str(),
            0,
            65536,
            10,
            AMQP_SASL_METHOD_PLAIN,
            config.user.c_str(),
            config.password.c_str()
        ));
        amqp_channel_open(state_.get(), channel_);
        require(amqp_get_rpc_reply(state_.get()));
        amqp_queue_declare(state_.get(), channel_, queue_, 0, 1, 0, 0, amqp_empty_table);
        require(amqp_get_rpc_reply(state_.get()));
        amqp_confirm_select(state_.get(), channel_);
        require(amqp_get_rpc_reply(state_.get()));
        amqp_basic_qos(state_.get(), channel_, 0, 1, 0);
        require(amqp_get_rpc_reply(state_.get()));
        amqp_basic_consume(
            state_.get(), channel_, queue_, amqp_empty_bytes, 0, 0, 0, amqp_empty_table
        );
        require(amqp_get_rpc_reply(state_.get()));
    }

    void publish(std::uint64_t id) const
    {
        const auto body = std::to_string(id);
        amqp_basic_properties_t attributes{};
        attributes._flags = AMQP_BASIC_DELIVERY_MODE_FLAG | AMQP_BASIC_CONTENT_TYPE_FLAG;
        attributes.delivery_mode = 2;
        attributes.content_type = amqp_cstring_bytes("text/plain");
        require(amqp_basic_publish(
            state_.get(),
            channel_,
            amqp_empty_bytes,
            queue_,
            1,
            0,
            &attributes,
            amqp_cstring_bytes(body.c_str())
        ));
    }

    bool quarantineOrReceive(db::DbConnectionPool &pool, bool &confirmed) const
    {
        // Read both deliveries and confirms from the same channel. ConsumeMessage is
        // specialized for deliveries and returns UNEXPECTED_STATE for a queued confirm.
        amqp_maybe_release_buffers(state_.get());
        constexpr timeval timeout{0, 200000};
        amqp_frame_t frame{};
        auto status = amqp_simple_wait_frame_noblock(state_.get(), &frame, &timeout);
        if (status == AMQP_STATUS_TIMEOUT)
        {
            return false;
        }
        require(status);
        if (frame.frame_type != AMQP_FRAME_METHOD || frame.channel != channel_)
        {
            throw std::runtime_error("Unexpected AMQP frame");
        }
        if (frame.payload.method.id == AMQP_BASIC_ACK_METHOD)
        {
            confirmed = true;
            return false;
        }
        if (frame.payload.method.id != AMQP_BASIC_DELIVER_METHOD)
        {
            throw std::runtime_error("AMQP publish was rejected or channel was closed");
        }
        const auto tag =
            static_cast<const amqp_basic_deliver_t *>(frame.payload.method.decoded)->delivery_tag;
        amqp_message_t message{};
        require(amqp_read_message(state_.get(), channel_, &message, 0));
        std::uint64_t id = 0;
        bool valid = message.body.len > 0 && message.body.len <= 20;
        if (valid)
        {
            const auto *body = static_cast<const char *>(message.body.bytes);
            const auto result = std::from_chars(body, body + message.body.len, id);
            valid = result.ec == std::errc{} && result.ptr == body + message.body.len && id > 0;
        }
        const auto bytes = message.body.len;
        amqp_destroy_message(&message);
        if (!valid)
        {
            quarantine(pool, bytes);
            require(amqp_basic_ack(state_.get(), channel_, tag, 0));
            return true;
        }
        // If the DB call fails the connection is dropped and the delivery is requeued.
        transfer(pool, id);
        require(amqp_basic_ack(state_.get(), channel_, tag, 0));
        return false;
    }

private:
    void quarantine(db::DbConnectionPool &pool, std::size_t length) const
    {
        auto lease = pool.acquireFor(500ms);
        if (!lease)
        {
            throw std::runtime_error("No SQL connection for MQ quarantine");
        }
        auto store = lease->prepare(
            "INSERT INTO ai_study.chat_outbox_quarantine "
            "(queue_name, payload_bytes, reason) VALUES (?, ?, 'invalid-event-id')"
        );
        store->setString(1, queueName_);
        store->setUInt64(2, length);
        if (store->executeUpdate() != 1)
        {
            throw std::runtime_error("MQ quarantine record could not be stored");
        }
    }

    static void transfer(db::DbConnectionPool &pool, std::uint64_t id)
    {
        auto lease = pool.acquireFor(500ms);
        if (!lease)
        {
            throw std::runtime_error("No SQL connection for MQ delivery");
        }
        lease->beginTransaction();
        {
            auto lock = lease->prepare(
                "SELECT event_id FROM ai_study.chat_outbox WHERE event_id = ? FOR UPDATE"
            );
            lock->setUInt64(1, id);
            std::unique_ptr<sql::ResultSet> present(lock->executeQuery());
            if (!present->next())
            {
                present.reset();
                lock.reset();
                lease->commitTransaction();
                return;
            }
        }
        auto insert = lease->prepare(
            "INSERT INTO ai_study.chat_messages "
            "(conversation_id, seq_no, role, content) "
            "SELECT conversation_id, seq_no, role, content FROM "
            "ai_study.chat_outbox WHERE event_id = ?"
        );
        insert->setUInt64(1, id);
        if (insert->executeUpdate() != 1)
        {
            throw std::runtime_error("Outbox row could not be moved");
        }
        auto erase = lease->prepare("DELETE FROM ai_study.chat_outbox WHERE event_id = ?");
        erase->setUInt64(1, id);
        if (erase->executeUpdate() != 1)
        {
            throw std::runtime_error("Outbox row disappeared");
        }
        lease->commitTransaction();
    }

    static constexpr amqp_channel_t channel_ = 1;
    std::unique_ptr<std::remove_pointer_t<amqp_connection_state_t>, Disconnect> state_;
    const std::string queueName_;
    amqp_bytes_t queue_;
};

std::optional<std::uint64_t> nextEvent(db::DbConnectionPool &pool)
{
    auto lease = pool.acquireFor(500ms);
    if (!lease)
    {
        return {};
    }
    auto query = lease->prepare(
        "SELECT event_id FROM ai_study.chat_outbox "
        "WHERE available_at <= CURRENT_TIMESTAMP ORDER BY event_id LIMIT 1"
    );
    std::unique_ptr<sql::ResultSet> row(query->executeQuery());
    if (!row->next())
    {
        return {};
    }
    return row->getUInt64(1);
}

void defer(db::DbConnectionPool &pool, std::uint64_t id)
{
    auto lease = pool.acquireFor(500ms);
    if (!lease)
    {
        return;
    }
    auto update = lease->prepare(
        "UPDATE ai_study.chat_outbox "
        "SET available_at = CURRENT_TIMESTAMP + INTERVAL 10 SECOND WHERE event_id = ?"
    );
    update->setUInt64(1, id);
    update->executeUpdate();
}
} // namespace

ChatOutbox::ChatOutbox(db::DbConnectionPool &pool, Config config)
    : pool_(pool), config_(std::move(config))
{
    if (config_.host.empty() || config_.port == 0 || config_.user.empty() ||
        config_.queue.empty() || config_.queue.size() > 255)
    {
        throw std::invalid_argument("Invalid RabbitMQ configuration");
    }
}

void ChatOutbox::start()
{
    worker_ = std::thread([this] { run(); });
}

ChatOutbox::~ChatOutbox()
{
    {
        std::lock_guard<std::mutex> lock(mutex_);
        stopping_ = true;
    }
    changed_.notify_all();
    if (worker_.joinable())
    {
        worker_.join();
    }
}

std::string ChatOutbox::metrics() const
{
    std::string result = "study_mq_errors_total " +
        std::to_string(errors_.load(std::memory_order_relaxed)) + "\nstudy_mq_quarantined_total " +
        std::to_string(quarantined_.load(std::memory_order_relaxed)) + "\n";
    try
    {
        if (auto lease = pool_.acquireFor(50ms))
        {
            auto query = lease->prepare("SELECT COUNT(*) FROM ai_study.chat_outbox");
            std::unique_ptr<sql::ResultSet> row(query->executeQuery());
            if (row->next())
            {
                result += "study_mq_outbox_backlog " + std::to_string(row->getUInt64(1)) + "\n";
            }
        }
    }
    catch (const std::exception &)
    {
        LOG_WARN << "Unable to read MQ backlog";
    }
    return result;
}

void ChatOutbox::run()
{
    auto stopping = [this]
    {
        std::lock_guard<std::mutex> lock(mutex_);
        return stopping_;
    };
    bool recovering = false;
    while (!stopping())
    {
        try
        {
            Broker broker(config_);
            const auto receive = [&](bool &confirmed)
            {
                if (broker.quarantineOrReceive(pool_, confirmed))
                {
                    ++quarantined_;
                    LOG_WARN << "Invalid RabbitMQ event archived";
                }
            };
            if (recovering)
            {
                LOG_INFO << "RabbitMQ outbox connected";
            }
            recovering = false;
            while (!stopping())
            {
                bool confirmed = false;
                if (const auto event = nextEvent(pool_))
                {
                    broker.publish(*event);
                    const auto until = std::chrono::steady_clock::now() + 3s;
                    while (!confirmed)
                    {
                        receive(confirmed);
                        if (std::chrono::steady_clock::now() >= until && !confirmed)
                        {
                            throw std::runtime_error("RabbitMQ confirm timed out");
                        }
                    }
                    defer(pool_, *event);
                }
                else
                {
                    receive(confirmed);
                }
            }
        }
        catch (const std::exception &)
        {
            ++errors_;
            if (!recovering)
            {
                LOG_WARN << "RabbitMQ outbox disconnected; messages remain in MySQL";
            }
            recovering = true;
            std::unique_lock<std::mutex> lock(mutex_);
            changed_.wait_for(lock, 1s, [this] { return stopping_; });
        }
    }
}
} // namespace http::queue
