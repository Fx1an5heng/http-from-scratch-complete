#pragma once

#include <nlohmann/json.hpp>
#include <onnxruntime_cxx_api.h>

#include <mutex>
#include <string>
#include <vector>

namespace http::media
{
class ImageClassifier
{
public:
    ImageClassifier(const std::string &model, const std::string &labelFile);
    nlohmann::json classify(const std::string &image);

private:
    Ort::Env environment_;//ONNX Runtime 全局运行环境
    Ort::Session session_;//加载进内存的神经网络模型会话
    std::string inputName_;
    std::string outputName_;//模型输出节点名
    std::vector<std::string> labels_;//1000 行英文分类词表
    std::mutex mutex_;
};
} // namespace http::media
