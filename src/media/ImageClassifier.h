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
    Ort::Env environment_;
    Ort::Session session_;
    std::string inputName_;
    std::string outputName_;
    std::vector<std::string> labels_;
    std::mutex mutex_;
};
} // namespace http::media
