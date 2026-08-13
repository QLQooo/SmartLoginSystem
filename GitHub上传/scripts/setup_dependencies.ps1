$ErrorActionPreference = 'Stop'

try {
    Write-Host "脚本已启动，正在检查依赖..." -ForegroundColor Cyan

    $root = Split-Path -Parent $PSScriptRoot
    $modelsDir = Join-Path $root 'models'
    $libsDir   = Join-Path $root 'libs\onnxruntime'
    $thirdDir  = Join-Path $root 'third_party\onnxruntime'
    New-Item -ItemType Directory -Force -Path $modelsDir, $libsDir, $thirdDir | Out-Null

    function Download-WithRetry {
        param([string]$Url, [string]$Dest, [int]$Retries = 5)
        for ($i = 1; $i -le $Retries; $i++) {
            try {
                Write-Host "  下载中（第 $i 次尝试）: $Url"
                Invoke-WebRequest -Uri $Url -OutFile $Dest -UseBasicParsing
                if ((Get-Item $Dest).Length -gt 0) {
                    Write-Host ("  完成 (" + [math]::Round((Get-Item $Dest).Length / 1MB, 1) + " MB)") -ForegroundColor Green
                    return
                }
            } catch {
                Write-Host "  第 $i 次尝试失败: $($_.Exception.Message)" -ForegroundColor Yellow
            }
            Start-Sleep -Seconds 2
        }
        throw "下载失败: $Url"
    }

    Write-Host "============================================="
    Write-Host " 开始下载依赖（模型 + ONNX Runtime）"
    Write-Host "============================================="

    # 1) SFace 人脸特征模型（约 36 MB）
    $sfaceUrl = 'https://github.com/opencv/opencv_zoo/raw/main/models/face_recognition_sface/face_recognition_sface_2021dec.onnx'
    $sfaceDest = Join-Path $modelsDir 'face_recognition_sface_2021dec.onnx'
    if (Test-Path $sfaceDest) {
        Write-Host "SFace 模型已存在，跳过"
    } else {
        Write-Host "[1/3] 下载 SFace 人脸特征模型 (~36 MB)..."
        try {
            Download-WithRetry -Url $sfaceUrl -Dest $sfaceDest
        } catch {
            Write-Host "  直连失败，改用镜像..."
            Download-WithRetry -Url ("https://ghfast.top/" + $sfaceUrl) -Dest $sfaceDest
        }
    }

    # 2) ONNX Runtime 压缩包（含 onnxruntime.dll 与头文件）
    $zipUrl = 'https://github.com/microsoft/onnxruntime/releases/download/v1.19.2/onnxruntime-win-x64-1.19.2.zip'
    $tmpDir = Join-Path $env:TEMP ("onnxruntime_setup_" + [guid]::NewGuid().ToString('N'))
    $zipPath = Join-Path $tmpDir 'onnxruntime.zip'
    New-Item -ItemType Directory -Force -Path $tmpDir | Out-Null

    $dllDest = Join-Path $libsDir 'onnxruntime.dll'
    $headerDest = Join-Path $thirdDir 'onnxruntime_c_api.h'
    if ((Test-Path $dllDest) -and (Test-Path $headerDest)) {
        Write-Host "ONNX Runtime 已存在，跳过"
    } else {
        Write-Host "[2/3] 下载 ONNX Runtime 1.19.2 (~130 MB)..."
        try {
            Download-WithRetry -Url $zipUrl -Dest $zipPath
        } catch {
            Write-Host "  直连失败，改用镜像..."
            Download-WithRetry -Url ("https://ghfast.top/" + $zipUrl) -Dest $zipPath
        }

        Write-Host "[3/3] 解压 onnxruntime.dll 和头文件..."
        Expand-Archive -Path $zipPath -DestinationPath $tmpDir -Force
        $dll = Get-ChildItem -Path $tmpDir -Recurse -Filter 'onnxruntime.dll' | Select-Object -First 1
        $hdr = Get-ChildItem -Path $tmpDir -Recurse -Filter 'onnxruntime_c_api.h' | Select-Object -First 1
        if (-not $dll -or -not $hdr) { throw "压缩包中未找到 onnxruntime.dll 或头文件" }
        Copy-Item -LiteralPath $dll.FullName -Destination $dllDest -Force
        Copy-Item -LiteralPath $hdr.FullName -Destination $headerDest -Force
        Remove-Item -LiteralPath $tmpDir -Recurse -Force
    }

    Write-Host ""
    Write-Host "=============================================" -ForegroundColor Green
    Write-Host " 全部就绪！用 Qt Creator 打开本项目 CMakeLists.txt 构建运行。" -ForegroundColor Green
    Write-Host "=============================================" -ForegroundColor Green
}
catch {
    Write-Host ""
    Write-Host "出错了: $_" -ForegroundColor Red
    Write-Host "请把上面的红色提示截图或复制发给我。" -ForegroundColor Yellow
}
finally {
    Read-Host "按回车键退出"
}
