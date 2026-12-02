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

Bytes decode(const std::string &text)
{
    if (text.size() < 4 || text.size() % 4 != 0)
    {
        throw invalidImage();
    }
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

Size imageSize(const Bytes &image)
{
    constexpr std::array<unsigned char, 8> png{137, 80, 78, 71, 13, 10, 26, 10};
    if (image.size() >= 24 && std::equal(png.begin(), png.end(), image.begin()))
    {
        const auto word = [&](std::size_t pos)
        {
            std::uint32_t result = 0;
            for (unsigned i = 0; i < 4; ++i)
            {
                result = result * 256 + image[pos + i];
            }
            return result;
        };
        if (word(8) != 13 || word(12) != 0x49484452)
        {
            throw invalidImage();
        }
        return {word(16), word(20)};
    }
    if (image.size() >= 4 && image[0] == 0xff && image[1] == 0xd8)
    {
        std::size_t pos = 2;
        while (pos + 3 < image.size() && image[pos++] == 0xff)
        {
            while (pos < image.size() && image[pos] == 0xff)
            {
                ++pos;
            }
            if (pos + 2 >= image.size())
            {
                break;
            }
            const auto marker = image[pos++];
            if (marker == 0xda || marker == 0xd9)
            {
                break;
            }
            if (marker == 1 || (marker >= 0xd0 && marker <= 0xd7))
            {
                continue;
            }
            const auto length = static_cast<std::size_t>((image[pos] << 8) | image[pos + 1]);
            if (length < 2 || length > image.size() - pos)
            {
                break;
            }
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

cv::Mat normalizedBlob(const std::string &text)
{
    const auto image = decode(text);
    const auto [width, height] = imageSize(image);
    if (width == 0 || height == 0 || width > 4096 || height > 4096 ||
        std::uint64_t(width) * height > 8 * 1024 * 1024)
    {
        throw invalidImage();
    }
    cv::Mat pixels;
    try
    {
        pixels = cv::imdecode(image, cv::IMREAD_COLOR | cv::IMREAD_IGNORE_ORIENTATION);
    }
    catch (const cv::Exception &)
    {
        throw invalidImage();
    }
    if (pixels.empty() || pixels.cols != static_cast<int>(width) ||
        pixels.rows != static_cast<int>(height))
    {
        throw invalidImage();
    }
    const auto scale = 256.0 / std::min(width, height);
    // Extreme aspect ratios can otherwise balloon even after the header size check.
    if (std::max(width, height) * scale > 4096)
    {
        throw invalidImage();
    }
    cv::Mat resized;
    cv::resize(pixels, resized, {}, scale, scale, cv::INTER_LINEAR);
    cv::Rect crop((resized.cols - 224) / 2, (resized.rows - 224) / 2, 224, 224);
    cv::Mat blob = cv::dnn::blobFromImage(resized(crop), 1.0 / 255.0, {}, {}, true);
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
    options.SetIntraOpNumThreads(1);
    return options;
}
} // namespace

ImageClassifier::ImageClassifier(const std::string &model, const std::string &labelFile)
    : environment_(ORT_LOGGING_LEVEL_WARNING, "StudyImage"),
      session_(environment_, model.c_str(), sessionOptions())
{
    std::ifstream contents(labelFile);
    std::string line;
    while (std::getline(contents, line))
    {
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
    if (session_.GetInputCount() != 1 || session_.GetOutputCount() != 1 || labels_.size() != 1000)
    {
        throw std::invalid_argument("MobileNetV2 requires one input, one output and 1000 labels");
    }
    const auto inputType = session_.GetInputTypeInfo(0);
    const auto tensor = inputType.GetTensorTypeAndShapeInfo();
    const auto shape = tensor.GetShape();
    if (tensor.GetElementType() != ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT || shape.size() != 4 ||
        (shape[0] != 1 && shape[0] != -1) || shape[1] != 3 || shape[2] != 224 || shape[3] != 224)
    {
        throw std::invalid_argument("Expected a MobileNetV2 float NCHW input");
    }
    Ort::AllocatorWithDefaultOptions names;
    inputName_ = session_.GetInputNameAllocated(0, names).get();
    outputName_ = session_.GetOutputNameAllocated(0, names).get();
}

nlohmann::json ImageClassifier::classify(const std::string &text)
{
    auto blob = normalizedBlob(text);
    constexpr std::array<std::int64_t, 4> shape{1, 3, 224, 224};
    auto memory = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
    auto input = Ort::Value::CreateTensor<float>(
        memory, blob.ptr<float>(), blob.total(), shape.data(), shape.size()
    );
    const char *inputName = inputName_.c_str();
    const char *outputName = outputName_.c_str();
    std::vector<Ort::Value> outputs;
    {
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
    if (!std::all_of(
            begin, begin + labels_.size(), [](float score) { return std::isfinite(score); }
        ))
    {
        throw std::runtime_error("Invalid MobileNet scores");
    }
    const auto *max = std::max_element(begin, begin + labels_.size());
    const auto sum = std::accumulate(begin, begin + labels_.size(), 0.0);
    double score = *max;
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
