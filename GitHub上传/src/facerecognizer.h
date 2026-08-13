#pragma once

#include <cstdint>
#include <string>
#include <vector>

// 一张检测到的人脸：框 + 置信度 + 5 个关键点（右眼、左眼、鼻尖、右嘴角、左嘴角）
struct FaceDet {
    float x = 0.f;       // 左上角 x（原始图像坐标）
    float y = 0.f;       // 左上角 y
    float w = 0.f;       // 宽
    float h = 0.f;       // 高
    float score = 0.f;   // 置信度
    float landmarks[10] = {0.f};  // 5 个关键点 (x,y) 对
};

// 人脸识别器：纯 C++ 实现（不依赖 Qt）
//  - 人脸检测：YuNet（ONNX），输入原始 BGR 图像
//  - 特征提取：SFace（ONNX），输出 128 维 L2 归一化特征
//  - 通过动态加载 onnxruntime.dll（LoadLibrary）调用 ONNX Runtime C API
class FaceRecognizer {
public:
    FaceRecognizer();
    ~FaceRecognizer();

    FaceRecognizer(const FaceRecognizer&) = delete;
    FaceRecognizer& operator=(const FaceRecognizer&) = delete;

    // 加载 onnxruntime.dll 与两个模型；失败时返回 false 并填充错误信息
    bool init(const std::string& yunetModelPath,
              const std::string& sfaceModelPath,
              std::string* errorMessage = nullptr);

    bool isReady() const { return ready_; }
    const std::string& lastError() const { return lastError_; }

    // 在 BGR24 图像中检测人脸（按置信度从高到低返回）
    std::vector<FaceDet> detect(const uint8_t* bgr, int width, int height) const;

    // 提取人脸 128 维特征（自动做 5 点对齐并归一化）
    bool extractEmbedding(const uint8_t* bgr, int width, int height,
                          const FaceDet& face, std::vector<float>& embedding) const;

    // 两个（已归一化）特征向量的余弦相似度
    static float cosineSimilarity(const std::vector<float>& a, const std::vector<float>& b);

    // 运行时 onnxruntime 版本号（用于界面展示/排错）
    static std::string runtimeVersion();

private:
    struct Impl;
    Impl* impl_ = nullptr;
    bool ready_ = false;
    std::string lastError_;
};
