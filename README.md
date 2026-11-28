# 研习室 · C++ HTTP Server 和 AI 学习助手

项目用 C++17、Muduo 和 MySQL 构建，支持多轮聊天、SSE、DeepSeek 与百炼、托管知识库、天气与时间工具、图片分类和语音合成。Redis 负责 Session 与限流，RabbitMQ 消费端异步搬迁已提交的 Outbox 事件。

[工程状态](PROJECT_STATUS.md) · [模块计划](PROJECT_PLAN.md) · [架构](ARCHITECTURE.md) · [Carl 参考审计](docs/reference/cppaiservice-v2/alignment.md#独立交付副本的参考核对) · [测试与部署](#跑完整测试)

## 工作区

日常开发在 WSL 的 `Ubuntu` 实例（26.04），项目位于 Linux ext4，和原项目同级。Ubuntu 24.04 是目标构建环境，完整测试在单独的 `Ubuntu-24.04` 实例完成。构建产物按发行版生成。

~~~powershell
wsl -d Ubuntu --cd /home/lenovo/projects_ai/http-from-scratch-complete
~~~

## 构建

在 Ubuntu 24.04 安装构建依赖。

~~~bash
sudo apt-get update
sudo apt-get install build-essential cmake curl python3 libboost-dev libmysqlcppconn-dev \
  nlohmann-json3-dev libcurl4-openssl-dev libssl-dev libargon2-dev libhiredis-dev \
  librabbitmq-dev libopencv-core-dev libopencv-dnn-dev libopencv-imgproc-dev libopencv-imgcodecs-dev
~~~

默认读取同级的 Muduo。确认已经构建 muduo_net 和 muduo_base，或者通过 -DMUDUO_ROOT=/path/to/muduo 指向正确位置。[Muduo 固定版本](https://github.com/chenshuo/muduo/tree/f1fc77e0c13b80e5086ff457362c8a86d1b609d4)

~~~bash
bash scripts/fetch_onnxruntime.sh
cmake -S . -B build/debug -DCMAKE_BUILD_TYPE=Debug
cmake --build build/debug --parallel 4
ctest --test-dir build/debug --output-on-failure
~~~

默认安装固定版本的 Microsoft ONNX Runtime 1.23.2，校验下载包 SHA-256。自有库可用 `-DONNXRUNTIME_ROOT=/path/to/onnxruntime` 指定。OpenCV 负责解码和预处理，ONNX Runtime 执行模型。[Microsoft ONNX Runtime 发布包](https://www.nuget.org/packages/Microsoft.ML.OnnxRuntime/1.23.2)

## 演示和配置

安装 MySQL 8 服务端和客户端二进制后，运行以下命令。演示启动独立、临时的 MySQL 实例和本地 Mock 模型。

~~~bash
python3 scripts/demo.py --build build/debug --port 8080
~~~

打开 [研习室](http://127.0.0.1:8080/)，注册、提问并刷新页面，从历史中恢复对话。演示数据随进程退出清理。

### 接入真实 DeepSeek

在 WSL 的项目根目录执行，输入时终端隐藏 Key。

~~~bash
read -rsp 'DeepSeek API Key: ' AI_DEEPSEEK_API_KEY; printf '\n'
export AI_DEEPSEEK_API_KEY
python3 scripts/demo.py --build build/debug --port 8081 --deepseek
~~~

打开 [真实 DeepSeek 演示](http://127.0.0.1:8081/)，注册、选择 DeepSeek，发一条问题并刷新检查历史。演示仍使用独立临时 MySQL。长期运行可以设置 `AI_DEEPSEEK_API_KEY_FILE`，让服务从文件读 Key。默认模型为 `deepseek-flash`，也可用 `AI_DEEPSEEK_MODEL` 指定模型。请求关闭思考模式、将生成上限设为 2048 tokens，并且默认超时为 30 秒。旧豆包会话会映射为 DeepSeek，下一次成功回复时保存新模型键。[DeepSeek 模型](https://api-docs.deepseek.com/quick_start/pricing/) · [Chat Completions](https://api-docs.deepseek.com/api/create-chat-completion/)

用自己的数据库和依赖时，按 [配置示例](config/study.env.example) 设置变量后运行 `build/debug/tcp_server`。默认 `HTTP_IO_THREADS=2`，分配到某个 I/O 线程的连接在关闭前都由它负责。默认 `HTTP_WORKERS=4`，负责阻塞的数据库与模型请求。`/healthz` 检查进程，`/readyz` 检查关键依赖，`/metrics` 提供运行指标。

~~~bash
curl -I http://127.0.0.1:8080/healthz
curl -fsS http://127.0.0.1:8080/readyz
~~~


### C++ 原生 HTTPS 演示

用本机测试证书启动独立的 MySQL 和 Mock 模型。证书的 SAN 与示例的 IP 地址对应。

~~~bash
mkdir -p build/local-tls
(umask 077
 openssl req -x509 -newkey ec -pkeyopt ec_paramgen_curve:P-256 -nodes -days 7 \
   -subj /CN=127.0.0.1 -addext subjectAltName=IP:127.0.0.1 \
   -keyout build/local-tls/server.key -out build/local-tls/server.pem)
python3 scripts/demo.py --build build/debug --port 18543 \
  --tls-cert build/local-tls/server.pem --tls-key build/local-tls/server.key
~~~

另开终端验证。

~~~bash
curl --cacert build/local-tls/server.pem https://127.0.0.1:18543/healthz
~~~

独立部署通过 HTTP_TLS_CERT、HTTP_TLS_KEY、HTTPS 的 HTTP_ORIGIN 启用原生 TLS。这种模式关闭 HTTP_TRUST_PROXY。Compose 可继续使用 Caddy，应用端保留回环 HTTP。

### 图片分类

配置好 ONNX 权重和标签文件后，登录并点击「选择图片分类」。支持 750 KB 以内的 JPG 或 PNG。选完会显示所选文件、预览、识别状态和类别置信度，图片操作也可在聊天生成期间使用。

### API 与工具配置

默认允许 `HTTP_ORIGIN` 自身。额外允许的浏览器来源通过 `HTTP_CORS_ORIGINS` 传入逗号分隔的完整 Origin。预检允许 GET、HEAD、POST、PATCH、DELETE，以及 Accept 和 Content-Type。会话 Cookie 继续使用 SameSite=Lax，跨站浏览器应用需要同站部署。会话管理提供 `GET /api/conversations`（按最近活跃时间 `updated_at DESC` 复合游标分页）、`PATCH /api/conversations/:id`（重命名）、`DELETE /api/conversations/:id`（级联删除）以及 `POST /api/conversations/:id/regenerate`（支持 JSON/SSE 原地替换末条回复）。工具模式支持 `AI_WEATHER_URL`、`AI_GEOCODING_URL` 和 `AI_TOOL_TIMEOUT_MS`，设 `AI_TIME_TOOL=0` 关闭时间工具。HTTP 回包包含 `X-Request-ID`，`HTTP_LOG_REQUESTS=1` 时可与模型、工具和 TTS 访问记录关联；原生 TLS 与 Caddy 入口均输出 `Strict-Transport-Security`、`X-Content-Type-Options` 与 `Referrer-Policy` 安全响应头。[Open-Meteo 城市查询](https://open-meteo.com/en/docs/geocoding-api)

### 前端构建与单包托管

产品级前端位于 `frontend/`（React 19 + TypeScript + Vite 6 + Tailwind CSS v4）。运行 `pnpm build` 生成单一 `frontend/dist/index.html`、`app.js`、`app.css`（无内联脚本与样式，兼容严格 CSP）。当 `frontend/dist/index.html` 存在时，根 `CMakeLists.txt` 与 `Dockerfile` 会自动将其作为默认 `STUDY_WEB_ROOT` 安装至 `/opt/http-study/share/http-study/web`；不存在时回退到 `web/`。生产构建自动隐藏开发态 Mock 面板并默认直连真实 C++ 后端。

## CMake 和测试

根 CMakeLists.txt 保留原来按顺序列依赖、源码、tcp_server 和链接库的写法。C++ 测试留在 tests/，原有目标名不变。Python 仅负责启动临时 MySQL/Redis/MQ、造模型响应和发真实 HTTP 请求，业务和单元测试仍以 C++ 实现。只有编译和 C++ 测试时，可以加 -DHTTP_INTEGRATION_TESTS=OFF。

## 跑完整测试

安装 MySQL 8 服务端和客户端、Redis Server 和 CLI、RabbitMQ Server、OpenSSL CLI 和 Caddy。RabbitMQ 集成测试会为临时 broker 启用本地管理插件。测试使用本地临时库、专用端口和可回收账户。

~~~bash
python3 tests/integration/mysql_fixture.py build/debug
python3 tests/integration/mysql_fixture.py build/debug -L tls
~~~

图片验收需要在 STUDY_TEST_ASSET_DIR 指向的绝对目录放入下列样本。Caddy 可通过 STUDY_CADDY_BIN 覆盖。依赖缺失的用例由 CTest 记录为 Skipped。

| 文件 | 来源及校验 |
|---|---|
| mobilenetv2-7.onnx | [ONNX 权重](https://media.githubusercontent.com/media/onnx/models/main/validated/vision/classification/mobilenet/model/mobilenetv2-7.onnx)，SHA-256 c1c513582d56afceff8516c73804e484c81c6a830712ab6d682253f4a3cd042f |
| synset.txt | [ImageNet 标签](https://raw.githubusercontent.com/onnx/models/main/validated/vision/classification/synset.txt)，SHA-256 acf75ef0abe89694b19056e0796401068b459c457baa30335f240c7692857355 |
| dog.jpg | [PyTorch Hub 样图](https://raw.githubusercontent.com/pytorch/hub/master/images/dog.jpg)，预期 Samoyed |

## 聊天压测

~~~bash
python3 scripts/benchmark_chat.py build/debug/tcp_server --clients 16 --turns 40
~~~

每个客户端独立登录并维护自己的对话。正式计时覆盖发送、历史读回、MySQL 持久化、Redis Session 续期和限流。模型为本地固定响应。脚本同时报告分路由延迟分位数、新建 Redis 连接数和 429 回归。

## 真实服务

- 用管理员账号按序各执行一次 sql/001 至 sql/007。应用账号在 ai_study.* 只需 SELECT、INSERT、UPDATE、DELETE。对已有库先备份，确认迁移状态再执行。未分配归属的旧对话保留在库中。
- Redis 要支持 GETEX，推荐已验收的 7.x。使用独立 ACL 用户和前缀，允许 GET、GETEX、SET、DEL、EVAL、INCR、TTL、EXPIRE、PING。REDIS_POOL_SIZE 默认 8，连接在工作线程之间按命令借还，断线后丢弃，后续请求重建。Redis 断开时受保护的 API 返回 503。
- RabbitMQ 账号需要在所选 vhost 中有队列配置、读写权限。不同数据库使用不同 MQ_QUEUE。定期查看 ai_study.chat_outbox 中的积压量。
- 百炼与 DeepSeek 共用 Chat Completions 传输。AI_RAG_MODEL 可设为已发布应用关联的知识库 pipeline ID。[百炼 API](https://help.aliyun.com/zh/model-studio/call-single-agent-application/)
- TTS 需要开通百度长文本合成，配置 API Key 和 Secret 或由环境注入访问令牌。[长文本 TTS](https://ai.baidu.com/ai-doc/SPEECH/ulbxh8rbu)
- 数据库、Redis 和 RabbitMQ 只通过受控内部网络访问。运行期 API Key 与口令用同名 _FILE 或服务密钥注入。

## Docker Compose 本地部署

在项目根目录生成本地口令文件。已有 `.env` 时沿用自己的配置。

~~~bash
if [ ! -e .env ]; then
  (umask 077
   for key in STUDY_MYSQL_PASSWORD STUDY_MYSQL_ROOT_PASSWORD STUDY_MQ_PASSWORD; do
     printf '%s=%s\n' "$key" "$(openssl rand -hex 24)"
   done > .env)
fi
docker compose up -d --build --wait
mkdir -p build
docker compose cp caddy:/data/caddy/pki/authorities/local/root.crt build/caddy-root.crt
curl --cacert build/caddy-root.crt https://localhost:8443/healthz
~~~

仅发布本机的 8443 端口。Caddy 使用本地 CA，连接时主机名用 `localhost`。上述命令可以验证健康状态和证书链。Compose 默认用独立的 MySQL、Redis、RabbitMQ 数据卷，并在新 MySQL 卷上按序应用迁移。已有数据库升级时手工执行尚未应用的 SQL。

所有云端供应商凭据（DeepSeek、阿里百炼、托管 RAG、百度 TTS）、防刷配置（`REGISTER_INVITE_CODE`、`REDIS_DAILY_CHAT_LIMIT`、`REDIS_DAILY_TTS_LIMIT`）以及图片模型路径（`IMAGE_MODEL_PATH=/models/mobilenetv2-7.onnx`、`IMAGE_LABELS_PATH=/models/synset.txt`）统一配置在被 Git 忽略的 `config/study.env`（权限 `600`）中，模型权重放在 `build/final-media`（或通过 `STUDY_ASSET_DIR` 指定）。需要临时对外分享受信任公网 HTTPS 时，可运行 `bash scripts/start_public_tunnel.sh` 启动 Cloudflare Quick Tunnel 并自动同步 `HTTP_CORS_ORIGINS`。停止本地栈用 `docker compose down`，命名卷会保留。

发布时通过 `STUDY_IMAGE` 设不可复用的版本标签。回滚到已构建的版本可用 `STUDY_IMAGE=http-study:previous docker compose up -d --no-deps --no-build --force-recreate app caddy`。切换前检查 SQL 迁移和旧版本的兼容性，必要时从备份恢复。应用重启时一起停 app 与 caddy，先启动 app，再启动 caddy，使代理重新加入应用网络命名空间。

## 反向代理与独立安装

~~~bash
cmake -S . -B build/release -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF
cmake --build build/release --parallel 4
sudo cmake --install build/release --prefix /opt/http-study
~~~

[systemd 单元](deploy/http-study.service)使用专用 study 账号和 /etc/http-study/study.env。[Caddyfile](deploy/Caddyfile) 要求公开域名、HTTPS 原点和回环上游正确对应。反代部署时开启 HTTP_TRUST_PROXY，并在公网验证自己的证书、Secure Cookie 和 SSE。Caddy 对公网隐藏内部指标和演示接口。[Caddy 反向代理](https://caddyserver.com/docs/caddyfile/directives/reverse_proxy)

Dockerfile 构建 Ubuntu 24.04 Release 镜像，应用以非 root 用户运行。使用 docker build -t http-study:local .。Linux host 网络可由主机代理转发到应用回环端口，或者给代理与应用共享同一个网络命名空间。挂载的权重和口令文件应只读。
