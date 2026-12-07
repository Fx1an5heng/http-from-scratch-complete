#include "ImageClassifier.h"
#include "app/Api.h"

#include <opencv2/dnn.hpp>
#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>
#include <openssl/evp.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <numeric>
#include <utility>

namespace http::media
{
namespace
{
using Bytes = std::vector<unsigned char>;
using Size = std::pair<std::uint32_t, std::uint32_t>;

app::ApiError invalidImage()
{
    return {HttpResponse::k400BadRequest, "Expected a valid bounded JPEG or PNG image"};
}

// 严格校验并解码纯 Base64 字符串为原始图片字节（不允许空白、换行或 data: 前缀）。
Bytes decode(const std::string &text)
{
    if (text.size() < 4 || text.size() % 4 != 0)
    {
        throw invalidImage();
    }
    // 统计末尾 '=' 填充个数（0、1 或 2 个），只校验末尾 '=' 之前的主体字符。
    const auto pad = text.back() != '=' ? 0 : (text[text.size() - 2] == '=' ? 2 : 1);
    const auto end = text.end() - pad;
    if (!std::all_of(
            text.begin(),
            end,
            [](char ch)
            {
                return (ch >= '0' && ch <= '9') || (ch >= 'A' && ch <= 'Z') ||
                    (ch >= 'a' && ch <= 'z') || ch == '+' || ch == '/';
            }
        ))
    {
        throw invalidImage();
    }
    // Base64 每 4 个字符解码成 3 字节；EVP_DecodeBlock 会按 3 字节对齐写入，需再裁掉末尾 pad 字节。
    Bytes out(text.size() / 4 * 3);
    const auto count = EVP_DecodeBlock(
        out.data(),
        reinterpret_cast<const unsigned char *>(text.data()),
        static_cast<int>(text.size())
    );
    if (count <= pad)
    {
        throw invalidImage();
    }
    out.resize(count - pad);
    return out;
}

// 在像素解码前直接解析 PNG/JPEG 二进制头读出宽高，防止超大尺寸“图片解压炸弹”撑爆内存。
Size imageSize(const Bytes &image)
{
    // PNG 固定 8 字节文件头魔数：\x89PNG\r\n\x1a\n
    constexpr std::array<unsigned char, 8> png{137, 80, 78, 71, 13, 10, 26, 10};
    if (image.size() >= 24 && std::equal(png.begin(), png.end(), image.begin()))
    {
        // 按大端序（网络字节序）读取 4 字节无符号整数。
        const auto word = [&](std::size_t pos)
        {
            std::uint32_t result = 0;
            for (unsigned i = 0; i < 4; ++i)
            {
                result = result * 256 + image[pos + i];
            }
            return result;
        };
        // 第一个块必须是长度为 13 的 IHDR（0x49484452），其第 16、20 字节分别为宽和高。
        if (word(8) != 13 || word(12) != 0x49484452)
        {
            throw invalidImage();
        }
        return {word(16), word(20)};
    }
    // JPEG 以 SOI 标记 0xFF 0xD8 开头，后续由若干个 0xFF <marker> 段组成。
    if (image.size() >= 4 && image[0] == 0xff && image[1] == 0xd8)
    {
        std::size_t pos = 2;
        while (pos + 3 < image.size() && image[pos++] == 0xff)
        {
            // JPEG 允许连续多个 0xFF 作为填充字节。
            while (pos < image.size() && image[pos] == 0xff)
            {
                ++pos;
            }
            if (pos + 2 >= image.size())
            {
                break;
            }
            const auto marker = image[pos++];
            // 0xDA (SOS 扫描数据开始) 或 0xD9 (EOI 文件结束) 之后不再有帧头段。
            if (marker == 0xda || marker == 0xd9)
            {
                break;
            }
            // 无长度字段的独立标记（TEM=0x01, RST0..RST7=0xD0..0xD7）。
            if (marker == 1 || (marker >= 0xd0 && marker <= 0xd7))
            {
                continue;
            }
            // 段长度包含自身 2 字节，因此至少为 2 且不能越界。
            const auto length = static_cast<std::size_t>((image[pos] << 8) | image[pos + 1]);
            if (length < 2 || length > image.size() - pos)
            {
                break;
            }
            // SOF0..SOF15 帧头（排除非帧头的 DHT=0xC4、JPG=0xC8、DAC=0xCC）里存有高(pos+3..4)和宽(pos+5..6)。
            if (marker >= 0xc0 && marker <= 0xcf && marker != 0xc4 && marker != 0xc8 &&
                marker != 0xcc)
            {
                if (length < 8)
                {
                    break;
                }
                return {
                    static_cast<unsigned>((image[pos + 5] << 8) | image[pos + 6]),
                    static_cast<unsigned>((image[pos + 3] << 8) | image[pos + 4])
                };
            }
            pos += length;
        }
    }
    throw invalidImage();
}

// 将 Base64 图片解码、校验尺寸，并按 MobileNetV2 训练规范预处理成 float[1, 3, 224, 224] 张量。
cv::Mat normalizedBlob(const std::string &text)
{
    const auto image = decode(text);
    const auto [width, height] = imageSize(image);
    // 限制单边不超过 4096、总像素不超过 8MP（先转 uint64_t 防乘法溢出）。
    if (width == 0 || height == 0 || width > 4096 || height > 4096 ||
        std::uint64_t(width) * height > 8 * 1024 * 1024)
    {
        throw invalidImage();
    }
    cv::Mat pixels;
    try
    {
        // 解码为 3 通道 BGR 彩色图，忽略 EXIF 旋转标记以和前面读出的原始宽高一致。
        pixels = cv::imdecode(image, cv::IMREAD_COLOR | cv::IMREAD_IGNORE_ORIENTATION);
    }
    catch (const cv::Exception &)
    {
        throw invalidImage();
    }
    // 核对真实解码出来的像素宽高与文件头一致，防伪造头信息。
    if (pixels.empty() || pixels.cols != static_cast<int>(width) ||
        pixels.rows != static_cast<int>(height))
    {
        throw invalidImage();
    }
    // 等比将短边缩放到 256 像素；若极端细长图导致长边缩放后超 4096 则直接拒绝。
    const auto scale = 256.0 / std::min(width, height);
    // Extreme aspect ratios can otherwise balloon even after the header size check.
    if (std::max(width, height) * scale > 4096)
    {
        throw invalidImage();
    }
    cv::Mat resized;
    cv::resize(pixels, resized, {}, scale, scale, cv::INTER_LINEAR);
    // 从正中心裁剪出 224x224 区域，缩放到 [0, 1] 并交换 BGR->RGB，输出连续 NCHW float 张量。
    cv::Rect crop((resized.cols - 224) / 2, (resized.rows - 224) / 2, 224, 224);
    cv::Mat blob = cv::dnn::blobFromImage(resized(crop), 1.0 / 255.0, {}, {}, true);
    // 按 ImageNet 数据集的 RGB 均值和标准差逐通道标准化。
    constexpr float mean[] = {0.485F, 0.456F, 0.406F};
    constexpr float deviation[] = {0.229F, 0.224F, 0.225F};
    for (int channel = 0; channel < 3; ++channel)
    {
        auto *values = blob.ptr<float>(0, channel);
        for (int i = 0; i < 224 * 224; ++i)
        {
            values[i] = (values[i] - mean[channel]) / deviation[channel];
        }
    }
    return blob;
}

Ort::SessionOptions sessionOptions()
{
    Ort::SessionOptions options;
    // 单次推理限制在 1 个算子内线程，避免和多个 Worker 线程并发时互相抢占 CPU。
    options.SetIntraOpNumThreads(1);
    return options;
}
} // namespace

// 启动时加载 ONNX 模型与 1000 类 ImageNet 标签文件，并校验模型输入张量签名。
ImageClassifier::ImageClassifier(const std::string &model, const std::string &labelFile)
    : environment_(ORT_LOGGING_LEVEL_WARNING, "StudyImage"),
      session_(environment_, model.c_str(), sessionOptions())
{
    std::ifstream contents(labelFile);
    std::string line;
    while (std::getline(contents, line))
    {
        // 兼容 Windows CRLF 换行，剥掉末尾 '\r'。
        if (!line.empty() && line.back() == '\r')
        {
            line.pop_back();
        }
        if (line.empty() || line.size() > 512 || labels_.size() >= 1000)
        {
            throw std::invalid_argument("Invalid classifier labels");
        }
        labels_.push_back(line);
    }
    // MobileNetV2 必须恰好有 1 个输入、1 个输出，且词表满 1000 行。
    if (session_.GetInputCount() != 1 || session_.GetOutputCount() != 1 || labels_.size() != 1000)
    {
        throw std::invalid_argument("MobileNetV2 requires one input, one output and 1000 labels");
    }
    const auto inputType = session_.GetInputTypeInfo(0);
    const auto tensor = inputType.GetTensorTypeAndShapeInfo();
    const auto shape = tensor.GetShape();
    // 校验输入类型为 float32，形状为 [1 或动态 -1, 3, 224, 224]（NCHW）。
    if (tensor.GetElementType() != ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT || shape.size() != 4 ||
        (shape[0] != 1 && shape[0] != -1) || shape[1] != 3 || shape[2] != 224 || shape[3] != 224)
    {
        throw std::invalid_argument("Expected a MobileNetV2 float NCHW input");
    }
    // 缓存输入、输出节点名称，供每次 classify() 推理传入。
    Ort::AllocatorWithDefaultOptions names;
    inputName_ = session_.GetInputNameAllocated(0, names).get();
    outputName_ = session_.GetOutputNameAllocated(0, names).get();
}

// 对传入的 Base64 图片执行完整分类推理，返回 {"label": ..., "confidence": ...}。
nlohmann::json ImageClassifier::classify(const std::string &text)
{
    auto blob = normalizedBlob(text);
    constexpr std::array<std::int64_t, 4> shape{1, 3, 224, 224};
    auto memory = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
    // 零拷贝包装 OpenCV blob 的内存为 ONNX 输入张量（blob 在整个函数返回前保持存活）。
    auto input = Ort::Value::CreateTensor<float>(
        memory, blob.ptr<float>(), blob.total(), shape.data(), shape.size()
    );
    const char *inputName = inputName_.c_str();
    const char *outputName = outputName_.c_str();
    std::vector<Ort::Value> outputs;
    {
        // 多 Worker 线程共享同一 Ort::Session，加锁串行执行推理。
        std::lock_guard<std::mutex> lock(mutex_);
        outputs = session_.Run(Ort::RunOptions{nullptr}, &inputName, &input, 1, &outputName, 1);
    }
    const auto &output = outputs.front();
    const auto info = output.GetTensorTypeAndShapeInfo();
    if (info.GetElementType() != ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT ||
        info.GetElementCount() != labels_.size())
    {
        throw std::runtime_error("Unexpected MobileNet output");
    }
    const auto *begin = output.GetTensorData<float>();
    // 拒绝 NaN / Inf 等异常浮点输出。
    if (!std::all_of(
            begin, begin + labels_.size(), [](float score) { return std::isfinite(score); }
        ))
    {
        throw std::runtime_error("Invalid MobileNet scores");
    }
    const auto *max = std::max_element(begin, begin + labels_.size());
    const auto sum = std::accumulate(begin, begin + labels_.size(), 0.0);
    double score = *max;
    // 若模型输出的是原始未归一化 logits（总和不为 1 或含负数），用减去最大值的稳定 Softmax 换算最高类概率。
    if (std::abs(sum - 1.0) > 0.001 || *std::min_element(begin, begin + labels_.size()) < 0)
    {
        double denominator = 0;
        for (std::size_t i = 0; i < labels_.size(); ++i)
        {
            denominator += std::exp(begin[i] - *max);
        }
        score = 1.0 / denominator;
    }
    return {{"label", labels_[max - begin]}, {"confidence", score}};
}
} // namespace http::media
