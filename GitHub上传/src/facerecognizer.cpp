#include "facerecognizer.h"

#include <windows.h>

// MinGW 兼容：ONNX Runtime 头文件使用 MSVC 风格的 _stdcall，MinGW 下映射为 __stdcall
#if defined(__GNUC__) && !defined(_stdcall)
#define _stdcall __stdcall
#endif

#include "onnxruntime_c_api.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <sstream>

namespace {

// ---------------------------------------------------------------------------
// ONNX Runtime 动态加载（避免与 MinGW 的链接问题）
// ---------------------------------------------------------------------------

struct OrtRuntime {
    const OrtApi* api = nullptr;
    HMODULE dll = nullptr;
    bool loaded = false;
    std::string error;
    std::string version;
};

OrtRuntime& runtime() {
    static OrtRuntime rt;
    return rt;
}

bool ensureApi(std::string* err) {
    OrtRuntime& rt = runtime();
    if (rt.loaded) return true;

    // 先找 exe 同目录，再找系统 PATH
    wchar_t modulePath[MAX_PATH] = {0};
    GetModuleFileNameW(nullptr, modulePath, MAX_PATH);
    std::wstring dir(modulePath);
    size_t pos = dir.find_last_of(L"\\/");
    if (pos != std::wstring::npos) dir = dir.substr(0, pos);

    const std::wstring candidates[] = {
        dir + L"\\onnxruntime.dll",
        L"onnxruntime.dll",
    };
    for (const auto& c : candidates) {
        rt.dll = LoadLibraryW(c.c_str());
        if (rt.dll) break;
    }
    if (!rt.dll) {
        std::ostringstream ss;
        ss << "无法加载 onnxruntime.dll（错误码 " << GetLastError()
           << "）。请先运行 scripts/setup_dependencies.ps1 下载推理库。";
        *err = ss.str();
        return false;
    }

    using OrtGetApiBaseFn = const OrtApiBase* (ORT_API_CALL*)();
    auto getApiBase = reinterpret_cast<OrtGetApiBaseFn>(GetProcAddress(rt.dll, "OrtGetApiBase"));
    if (!getApiBase) {
        *err = "onnxruntime.dll 中未找到 OrtGetApiBase 入口。";
        return false;
    }
    const OrtApiBase* base = getApiBase();
    if (!base) {
        *err = "OrtGetApiBase 返回空。";
        return false;
    }
    rt.api = base->GetApi(ORT_API_VERSION);
    if (!rt.api) {
        *err = "获取 ONNX Runtime API 失败。";
        return false;
    }
    if (base->GetVersionString) rt.version = base->GetVersionString();
    rt.loaded = true;
    return true;
}

bool checkStatus(const OrtApi* api, OrtStatus* status, std::string& err) {
    if (!status) return true;
    const char* msg = api->GetErrorMessage(status);
    err = msg ? msg : "ONNX Runtime 未知错误";
    api->ReleaseStatus(status);
    return false;
}

// 获取 OrtValue 张量的元素个数
bool tensorElementCount(const OrtApi* api, OrtValue* value, size_t* count, std::string& err) {
    OrtTypeInfo* typeInfo = nullptr;
    if (!checkStatus(api, api->GetTypeInfo(value, &typeInfo), err)) return false;
    const OrtTensorTypeAndShapeInfo* tensorInfo = nullptr;
    bool ok = checkStatus(api, api->CastTypeInfoToTensorInfo(typeInfo, &tensorInfo), err);
    api->ReleaseTypeInfo(typeInfo);
    if (!ok) return false;
    // 注意：tensorInfo 归 typeInfo 所有，不能单独 Release，只需释放 typeInfo
    return checkStatus(api, api->GetTensorShapeElementCount(tensorInfo, count), err);
}

// ---------------------------------------------------------------------------
// 单个 ONNX 模型的封装
// ---------------------------------------------------------------------------

struct OnnxModel {
    const OrtApi* api = nullptr;
    OrtEnv* env = nullptr;
    OrtSessionOptions* options = nullptr;
    OrtSession* session = nullptr;
    OrtAllocator* allocator = nullptr;
    std::vector<std::string> inputNames;
    std::vector<std::string> outputNames;
    bool ok = false;

    void release() {
        if (!api) return;
        if (session) api->ReleaseSession(session);
        if (options) api->ReleaseSessionOptions(options);
        if (env) api->ReleaseEnv(env);
        session = nullptr;
        options = nullptr;
        env = nullptr;
        api = nullptr;
    }

    bool init(const std::string& modelPath, std::string& err) {
        api = runtime().api;
        if (!api) {
            err = runtime().error.empty() ? "ONNX Runtime 未加载" : runtime().error;
            return false;
        }
        // 用 ERROR 级别避免模型 initializer 等无害警告刷屏
        if (!checkStatus(api, api->CreateEnv(ORT_LOGGING_LEVEL_ERROR, "smart-login", &env), err)) {
            api = nullptr;
            return false;
        }
        if (!checkStatus(api, api->CreateSessionOptions(&options), err)) {
            release();
            return false;
        }
        (void)api->SetIntraOpNumThreads(options, 4);
        (void)api->SetSessionGraphOptimizationLevel(options, ORT_ENABLE_ALL);

        std::wstring widePath(modelPath.begin(), modelPath.end());
        if (!checkStatus(api, api->CreateSession(env, widePath.c_str(), options, &session), err)) {
            release();
            return false;
        }
        if (!checkStatus(api, api->GetAllocatorWithDefaultOptions(&allocator), err)) {
            release();
            return false;
        }

        size_t count = 0;
        (void)api->SessionGetInputCount(session, &count);
        for (size_t i = 0; i < count; ++i) {
            char* name = nullptr;
            if (!checkStatus(api, api->SessionGetInputName(session, i, allocator, &name), err)) {
                release();
                return false;
            }
            inputNames.emplace_back(name ? name : "");
            if (name) allocator->Free(allocator, name);
        }
        (void)api->SessionGetOutputCount(session, &count);
        for (size_t i = 0; i < count; ++i) {
            char* name = nullptr;
            if (!checkStatus(api, api->SessionGetOutputName(session, i, allocator, &name), err)) {
                release();
                return false;
            }
            outputNames.emplace_back(name ? name : "");
            if (name) allocator->Free(allocator, name);
        }
        ok = true;
        return true;
    }

    // 单输入单输出模型推理（SFace 使用）
    bool runSingle(const std::vector<float>& input,
                   const std::vector<int64_t>& shape,
                   std::vector<float>& output,
                   std::string& err) const {
        OrtMemoryInfo* mem = nullptr;
        if (!checkStatus(api, api->CreateCpuMemoryInfo(OrtArenaAllocator, OrtMemTypeDefault, &mem), err))
            return false;

        OrtValue* inValue = nullptr;
        bool ok = checkStatus(api, api->CreateTensorWithDataAsOrtValue(
                                       mem, const_cast<float*>(input.data()),
                                       input.size() * sizeof(float),
                                       shape.data(), shape.size(),
                                       ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT, &inValue), err);
        api->ReleaseMemoryInfo(mem);
        if (!ok) return false;

        const char* inName = inputNames.empty() ? "input" : inputNames[0].c_str();
        const char* outName = outputNames.empty() ? "output" : outputNames[0].c_str();
        OrtValue* outValue = nullptr;
        ok = checkStatus(api, api->Run(session, nullptr, &inName, &inValue, 1,
                                       &outName, 1, &outValue), err);
        if (ok) {
            float* data = nullptr;
            ok = checkStatus(api, api->GetTensorMutableData(outValue, reinterpret_cast<void**>(&data)), err);
            if (ok) {
                size_t elements = 0;
                ok = tensorElementCount(api, outValue, &elements, err);
                if (ok) output.assign(data, data + elements);
            }
            api->ReleaseValue(outValue);
        }
        api->ReleaseValue(inValue);
        return ok;
    }

    ~OnnxModel() { release(); }
};

// ---------------------------------------------------------------------------
// 图像处理小工具
// ---------------------------------------------------------------------------

// 双线性缩放到 dstW x dstH（BGR，三通道）
void resizeBilinear(const uint8_t* src, int srcW, int srcH,
                    uint8_t* dst, int dstW, int dstH) {
    for (int y = 0; y < dstH; ++y) {
        float sy = (srcH > 1) ? (y * (srcH - 1) / float(dstH - 1)) : 0.f;
        int y0 = std::min(int(sy), srcH - 1);
        int y1 = std::min(y0 + 1, srcH - 1);
        float fy = sy - y0;
        for (int x = 0; x < dstW; ++x) {
            float sx = (srcW > 1) ? (x * (srcW - 1) / float(dstW - 1)) : 0.f;
            int x0 = std::min(int(sx), srcW - 1);
            int x1 = std::min(x0 + 1, srcW - 1);
            float fx = sx - x0;
            for (int c = 0; c < 3; ++c) {
                float v =
                    src[(y0 * srcW + x0) * 3 + c] * (1 - fx) * (1 - fy) +
                    src[(y0 * srcW + x1) * 3 + c] * fx * (1 - fy) +
                    src[(y1 * srcW + x0) * 3 + c] * (1 - fx) * fy +
                    src[(y1 * srcW + x1) * 3 + c] * fx * fy;
                dst[(y * dstW + x) * 3 + c] = uint8_t(v + 0.5f);
            }
        }
    }
}

// ---------------------------------------------------------------------------
// 相似变换（与 OpenCV FaceRecognizerSF::getSimilarityTransformMatrix 一致）
// ---------------------------------------------------------------------------

struct Mat22 {
    double m[2][2];
};

Mat22 mat22Mul(const Mat22& a, const Mat22& b) {
    Mat22 r;
    for (int i = 0; i < 2; ++i)
        for (int j = 0; j < 2; ++j)
            r.m[i][j] = a.m[i][0] * b.m[0][j] + a.m[i][1] * b.m[1][j];
    return r;
}

// 2x2 矩阵 SVD：A = U * diag(s) * Vt
void svd2x2(double a00, double a01, double a10, double a11,
            double& s1, double& s2, double u[2][2], double vt[2][2]) {
    // A^T A = [[p, q], [q, r]]
    double p = a00 * a00 + a10 * a10;
    double q = a00 * a01 + a10 * a11;
    double r = a01 * a01 + a11 * a11;
    double tr = p + r;
    double disc = std::sqrt(std::max(0.0, (p - r) * (p - r) + 4.0 * q * q));
    double l1 = (tr + disc) / 2.0;
    double l2 = (tr - disc) / 2.0;
    s1 = std::sqrt(std::max(l1, 0.0));
    s2 = std::sqrt(std::max(l2, 0.0));

    // 最大特征值对应特征向量 v1 = [q, l1 - p]
    double v1x = q, v1y = l1 - p;
    double n1 = std::hypot(v1x, v1y);
    if (n1 < 1e-12) { v1x = 1.0; v1y = 0.0; n1 = 1.0; }
    v1x /= n1; v1y /= n1;
    double v2x = -v1y, v2y = v1x;

    // U 的列 = A * v / s
    u[0][0] = (a00 * v1x + a01 * v1y) / s1;
    u[1][0] = (a10 * v1x + a11 * v1y) / s1;
    u[0][1] = (a00 * v2x + a01 * v2y) / s2;
    u[1][1] = (a10 * v2x + a11 * v2y) / s2;
    vt[0][0] = v1x; vt[0][1] = v2x;
    vt[1][0] = v1y; vt[1][1] = v2y;
}

// 由 5 个源关键点计算到标准参考点的相似变换矩阵 T（2x3，输出到 dst 坐标）
void similarityTransform(const float src[5][2], double T[2][3]) {
    const double dst[5][2] = {
        {38.2946, 51.6963}, {73.5318, 51.5014}, {56.0252, 71.7366},
        {41.5493, 92.3655}, {70.7299, 92.2041}
    };
    const double dstMean[2] = {56.0262, 71.9008};

    double srcMean[2] = {0, 0};
    for (int i = 0; i < 5; ++i) {
        srcMean[0] += src[i][0] / 5.0;
        srcMean[1] += src[i][1] / 5.0;
    }
    double srcDemean[5][2], dstDemean[5][2];
    for (int i = 0; i < 5; ++i) {
        srcDemean[i][0] = src[i][0] - srcMean[0];
        srcDemean[i][1] = src[i][1] - srcMean[1];
        dstDemean[i][0] = dst[i][0] - dstMean[0];
        dstDemean[i][1] = dst[i][1] - dstMean[1];
    }

    double A00 = 0, A01 = 0, A10 = 0, A11 = 0;
    for (int i = 0; i < 5; ++i) {
        A00 += dstDemean[i][0] * srcDemean[i][0];
        A01 += dstDemean[i][0] * srcDemean[i][1];
        A10 += dstDemean[i][1] * srcDemean[i][0];
        A11 += dstDemean[i][1] * srcDemean[i][1];
    }
    A00 /= 5; A01 /= 5; A10 /= 5; A11 /= 5;

    double d[2] = {1.0, 1.0};
    double detA = A00 * A11 - A01 * A10;
    if (detA < 0) d[1] = -1;

    double s1, s2, u[2][2], vt[2][2];
    svd2x2(A00, A01, A10, A11, s1, s2, u, vt);
    double smax = std::max(s1, s2);
    double tol = smax * 2.0 * 1.175494351e-38f;  // FLT_MIN
    int rank = 0;
    if (s1 > tol) ++rank;
    if (s2 > tol) ++rank;

    double detU = u[0][0] * u[1][1] - u[0][1] * u[1][0];
    double detVt = vt[0][0] * vt[1][1] - vt[0][1] * vt[1][0];

    Mat22 rotation;
    Mat22 matU = {{{u[0][0], u[0][1]}, {u[1][0], u[1][1]}}};
    Mat22 matVt = {{{vt[0][0], vt[0][1]}, {vt[1][0], vt[1][1]}}};
    if (rank == 1) {
        Mat22 uvt = mat22Mul(matU, matVt);
        if (detU * detVt > 0) {
            rotation = uvt;
        } else {
            double tmp = d[1];
            d[1] = -1;
            Mat22 D = {{{d[0], 0}, {0, d[1]}}};
            rotation = mat22Mul(matU, mat22Mul(D, matVt));
            d[1] = tmp;
        }
    } else {
        Mat22 D = {{{d[0], 0}, {0, d[1]}}};
        rotation = mat22Mul(matU, mat22Mul(D, matVt));
    }

    double var1 = 0, var2 = 0;
    for (int i = 0; i < 5; ++i) {
        var1 += srcDemean[i][0] * srcDemean[i][0];
        var2 += srcDemean[i][1] * srcDemean[i][1];
    }
    var1 /= 5;
    var2 /= 5;
    double scale = (s1 * d[0] + s2 * d[1]) / (var1 + var2);

    double ts0 = rotation.m[0][0] * srcMean[0] + rotation.m[0][1] * srcMean[1];
    double ts1 = rotation.m[1][0] * srcMean[0] + rotation.m[1][1] * srcMean[1];
    T[0][2] = dstMean[0] - scale * ts0;
    T[1][2] = dstMean[1] - scale * ts1;
    T[0][0] = rotation.m[0][0] * scale;
    T[0][1] = rotation.m[0][1] * scale;
    T[1][0] = rotation.m[1][0] * scale;
    T[1][1] = rotation.m[1][1] * scale;
}

// 用仿射变换 T 把 src（BGR）warp 到 dstSize x dstSize
void warpAffineBGR(const uint8_t* src, int srcW, int srcH,
                   uint8_t* dst, int dstSize, const double T[2][3]) {
    // 求 T 的逆
    double det = T[0][0] * T[1][1] - T[0][1] * T[1][0];
    if (std::fabs(det) < 1e-12) det = 1e-12;
    double inv[2][3];
    inv[0][0] = T[1][1] / det;
    inv[0][1] = -T[0][1] / det;
    inv[1][0] = -T[1][0] / det;
    inv[1][1] = T[0][0] / det;
    inv[0][2] = -(inv[0][0] * T[0][2] + inv[0][1] * T[1][2]);
    inv[1][2] = -(inv[1][0] * T[0][2] + inv[1][1] * T[1][2]);

    for (int y = 0; y < dstSize; ++y) {
        for (int x = 0; x < dstSize; ++x) {
            double sx = inv[0][0] * x + inv[0][1] * y + inv[0][2];
            double sy = inv[1][0] * x + inv[1][1] * y + inv[1][2];
            if (sx < 0 || sy < 0 || sx > srcW - 1 || sy > srcH - 1) {
                std::memset(dst + (y * dstSize + x) * 3, 0, 3);
                continue;
            }
            int x0 = std::min(int(sx), srcW - 1);
            int x1 = std::min(x0 + 1, srcW - 1);
            int y0 = std::min(int(sy), srcH - 1);
            int y1 = std::min(y0 + 1, srcH - 1);
            float fx = float(sx - x0);
            float fy = float(sy - y0);
            for (int c = 0; c < 3; ++c) {
                float v =
                    src[(y0 * srcW + x0) * 3 + c] * (1 - fx) * (1 - fy) +
                    src[(y0 * srcW + x1) * 3 + c] * fx * (1 - fy) +
                    src[(y1 * srcW + x0) * 3 + c] * (1 - fx) * fy +
                    src[(y1 * srcW + x1) * 3 + c] * fx * fy;
                dst[(y * dstSize + x) * 3 + c] = uint8_t(v + 0.5f);
            }
        }
    }
}

// ---------------------------------------------------------------------------
// NMS
// ---------------------------------------------------------------------------

struct RawDet {
    float score;
    float x1, y1, x2, y2;
    float landmarks[10];
};

void nms(std::vector<RawDet>& dets, float iouThreshold, int topK) {
    std::sort(dets.begin(), dets.end(),
              [](const RawDet& a, const RawDet& b) { return a.score > b.score; });
    if (static_cast<int>(dets.size()) > topK) dets.resize(topK);
    std::vector<bool> removed(dets.size(), false);
    std::vector<RawDet> kept;
    for (size_t i = 0; i < dets.size(); ++i) {
        if (removed[i]) continue;
        kept.push_back(dets[i]);
        for (size_t j = i + 1; j < dets.size(); ++j) {
            if (removed[j]) continue;
            float ix1 = std::max(dets[i].x1, dets[j].x1);
            float iy1 = std::max(dets[i].y1, dets[j].y1);
            float ix2 = std::min(dets[i].x2, dets[j].x2);
            float iy2 = std::min(dets[i].y2, dets[j].y2);
            float iw = std::max(0.f, ix2 - ix1 + 1);
            float ih = std::max(0.f, iy2 - iy1 + 1);
            float inter = iw * ih;
            float areaI = (dets[i].x2 - dets[i].x1 + 1) * (dets[i].y2 - dets[i].y1 + 1);
            float areaJ = (dets[j].x2 - dets[j].x1 + 1) * (dets[j].y2 - dets[j].y1 + 1);
            float iou = inter / (areaI + areaJ - inter + 1e-6f);
            if (iou > iouThreshold) removed[j] = true;
        }
    }
    dets.swap(kept);
}

}  // namespace

// ---------------------------------------------------------------------------
// FaceRecognizer::Impl
// ---------------------------------------------------------------------------

struct FaceRecognizer::Impl {
    OnnxModel yunet;
    OnnxModel sface;
};

FaceRecognizer::FaceRecognizer() : impl_(new Impl) {}

FaceRecognizer::~FaceRecognizer() {
    delete impl_;
}

bool FaceRecognizer::init(const std::string& yunetModelPath,
                          const std::string& sfaceModelPath,
                          std::string* errorMessage) {
    auto fail = [&](const std::string& msg) {
        lastError_ = msg;
        if (errorMessage) *errorMessage = msg;
        return false;
    };
    if (!ensureApi(&lastError_)) {
        if (errorMessage) *errorMessage = lastError_;
        return false;
    }
    if (yunetModelPath.empty() || sfaceModelPath.empty())
        return fail("模型路径不能为空。");

    FILE* fp = nullptr;
    if (fopen_s(&fp, yunetModelPath.c_str(), "rb") != 0 || !fp)
        return fail("找不到人脸检测模型：" + yunetModelPath);
    fclose(fp);
    fp = nullptr;
    if (fopen_s(&fp, sfaceModelPath.c_str(), "rb") != 0 || !fp)
        return fail("找不到人脸特征模型：" + sfaceModelPath);
    fclose(fp);

    std::string err;
    if (!impl_->yunet.init(yunetModelPath, err))
        return fail("人脸检测模型加载失败：" + err);
    if (!impl_->sface.init(sfaceModelPath, err)) {
        impl_->yunet.release();
        return fail("人脸特征模型加载失败：" + err);
    }
    ready_ = true;
    return true;
}

std::string FaceRecognizer::runtimeVersion() {
    if (!ensureApi(&runtime().error)) return "";
    return runtime().version;
}

std::vector<FaceDet> FaceRecognizer::detect(const uint8_t* bgr, int width, int height) const {
    std::vector<FaceDet> result;
    if (!ready_ || !bgr || width <= 0 || height <= 0 || !impl_->yunet.ok)
        return result;

    constexpr int kInput = 640;
    std::vector<uint8_t> resized(kInput * kInput * 3);
    resizeBilinear(bgr, width, height, resized.data(), kInput, kInput);

    // NCHW 输入，通道顺序 BGR（与 OpenCV 官方实现一致，值范围 0-255）
    std::vector<float> blob(3 * kInput * kInput);
    for (int c = 0; c < 3; ++c)
        for (int i = 0; i < kInput * kInput; ++i)
            blob[c * kInput * kInput + i] = resized[i * 3 + c];

    const std::vector<int64_t> shape = {1, 3, kInput, kInput};
    OrtMemoryInfo* mem = nullptr;
    std::string err;
    const OrtApi* api = impl_->yunet.api;
    if (!checkStatus(api, api->CreateCpuMemoryInfo(OrtArenaAllocator, OrtMemTypeDefault, &mem), err))
        return result;

    OrtValue* inValue = nullptr;
    if (!checkStatus(api, api->CreateTensorWithDataAsOrtValue(
                              mem, blob.data(), blob.size() * sizeof(float),
                              shape.data(), shape.size(),
                              ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT, &inValue), err)) {
        api->ReleaseMemoryInfo(mem);
        return result;
    }
    api->ReleaseMemoryInfo(mem);

    const char* inName = impl_->yunet.inputNames.empty() ? "input" : impl_->yunet.inputNames[0].c_str();
    const char* outNames[] = {
        "cls_8", "cls_16", "cls_32",
        "obj_8", "obj_16", "obj_32",
        "bbox_8", "bbox_16", "bbox_32",
        "kps_8", "kps_16", "kps_32"
    };
    OrtValue* outs[12] = {nullptr};
    bool ok = checkStatus(api, api->Run(impl_->yunet.session, nullptr, &inName, &inValue, 1,
                                        outNames, 12, outs), err);
    api->ReleaseValue(inValue);
    if (!ok) return result;

    std::vector<std::vector<float>> tensors(12);
    for (int i = 0; i < 12; ++i) {
        if (!outs[i]) {
            ok = false;
            break;
        }
        float* data = nullptr;
        ok = checkStatus(api, api->GetTensorMutableData(outs[i], reinterpret_cast<void**>(&data)), err);
        if (!ok) break;
        size_t n = 0;
        ok = tensorElementCount(api, outs[i], &n, err);
        if (!ok) break;
        tensors[i].assign(data, data + n);
    }
    for (int i = 0; i < 12; ++i)
        if (outs[i]) api->ReleaseValue(outs[i]);
    if (!ok) return result;

    const std::vector<float>* cls[3] = {&tensors[0], &tensors[1], &tensors[2]};
    const std::vector<float>* obj[3] = {&tensors[3], &tensors[4], &tensors[5]};
    const std::vector<float>* bbox[3] = {&tensors[6], &tensors[7], &tensors[8]};
    const std::vector<float>* kps[3] = {&tensors[9], &tensors[10], &tensors[11]};

    constexpr float kConf = 0.60f;
    constexpr float kNms = 0.30f;
    constexpr int kTopK = 5000;
    std::vector<RawDet> raw;
    for (int si = 0; si < 3; ++si) {
        int stride = (si == 0) ? 8 : (si == 1) ? 16 : 32;
        int grid = kInput / stride;
        for (int r = 0; r < grid; ++r) {
            for (int c = 0; c < grid; ++c) {
                size_t idx = size_t(r) * grid + c;
                float clsScore = std::clamp((*cls[si])[idx], 0.f, 1.f);
                float objScore = std::clamp((*obj[si])[idx], 0.f, 1.f);
                float score = std::sqrt(clsScore * objScore);
                if (score < kConf) continue;

                const float* b = bbox[si]->data() + idx * 4;
                float cx = (c + b[0]) * stride;
                float cy = (r + b[1]) * stride;
                float w = std::exp(b[2]) * stride;
                float h = std::exp(b[3]) * stride;

                RawDet det;
                det.score = score;
                det.x1 = cx - w / 2.f;
                det.y1 = cy - h / 2.f;
                det.x2 = det.x1 + w;
                det.y2 = det.y1 + h;
                const float* k = kps[si]->data() + idx * 10;
                for (int n = 0; n < 5; ++n) {
                    det.landmarks[n * 2] = (k[n * 2] + c) * stride;
                    det.landmarks[n * 2 + 1] = (k[n * 2 + 1] + r) * stride;
                }
                raw.push_back(det);
            }
        }
    }
    nms(raw, kNms, kTopK);

    // 检测结果位于 640x640 输入坐标系，换算回原始图像坐标
    const float sx = float(width) / float(kInput);
    const float sy = float(height) / float(kInput);
    result.reserve(raw.size());
    for (const auto& det : raw) {
        FaceDet fd;
        fd.x = det.x1 * sx;
        fd.y = det.y1 * sy;
        fd.w = (det.x2 - det.x1) * sx;
        fd.h = (det.y2 - det.y1) * sy;
        fd.score = det.score;
        for (int n = 0; n < 5; ++n) {
            fd.landmarks[n * 2] = det.landmarks[n * 2] * sx;
            fd.landmarks[n * 2 + 1] = det.landmarks[n * 2 + 1] * sy;
        }
        result.push_back(fd);
    }
    return result;
}

bool FaceRecognizer::extractEmbedding(const uint8_t* bgr, int width, int height,
                                      const FaceDet& face,
                                      std::vector<float>& embedding) const {
    embedding.clear();
    if (!ready_ || !bgr || width <= 0 || height <= 0 || !impl_->sface.ok)
        return false;

    // 5 点对齐到 112x112
    float src[5][2];
    for (int i = 0; i < 5; ++i) {
        src[i][0] = face.landmarks[i * 2];
        src[i][1] = face.landmarks[i * 2 + 1];
    }
    double T[2][3];
    similarityTransform(src, T);

    constexpr int kSize = 112;
    std::vector<uint8_t> aligned(kSize * kSize * 3);
    warpAffineBGR(bgr, width, height, aligned.data(), kSize, T);

    // 输入 blob：1x3x112x112，通道 RGB（BGR -> RGB），值 0-255
    std::vector<float> blob(3 * kSize * kSize);
    for (int i = 0; i < kSize * kSize; ++i) {
        blob[0 * kSize * kSize + i] = aligned[i * 3 + 2];  // R
        blob[1 * kSize * kSize + i] = aligned[i * 3 + 1];  // G
        blob[2 * kSize * kSize + i] = aligned[i * 3 + 0];  // B
    }
    const std::vector<int64_t> shape = {1, 3, kSize, kSize};
    std::string err;
    if (!impl_->sface.runSingle(blob, shape, embedding, err))
        return false;
    if (embedding.empty()) return false;

    // L2 归一化（与 OpenCV 的 match 一致）
    double norm = 0;
    for (float v : embedding) norm += double(v) * v;
    norm = std::sqrt(norm);
    if (norm < 1e-12) {
        embedding.clear();
        return false;
    }
    for (float& v : embedding) v = float(v / norm);
    return true;
}

float FaceRecognizer::cosineSimilarity(const std::vector<float>& a,
                                       const std::vector<float>& b) {
    if (a.size() != b.size() || a.empty()) return 0.f;
    double dot = 0;
    for (size_t i = 0; i < a.size(); ++i) dot += double(a[i]) * b[i];
    return float(dot);
}
