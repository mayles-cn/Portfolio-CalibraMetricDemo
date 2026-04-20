# Calibra Metric Demo

A Qt + OpenCV desktop demo for camera calibration from images or video, with real-time visualization and distortion correction preview.

## Overview

Calibra Metric Demo focuses on intrinsic calibration workflow:

1. Load image set or video.
2. Detect chessboard corners.
3. Solve camera matrix and distortion coefficients.
4. Visualize detection/undistortion result in side-by-side preview.

The project ships with built-in assets (`8` images + `1` video) for out-of-the-box demo.

## Features

- Multi-source input: local images, local video, and built-in qrc resources.
- Calibration pipeline based on `cv::calibrateCamera`.
- Robust corner detection fallback chain:
  `findChessboardCorners` -> `findChessboardCornersSB` -> custom line-grid fallback.
- Real-time video preview with async calibration task to keep UI responsive.
- Side-by-side panels for original vs processed frame.
- Drag-and-drop support for images/videos.
- Save and load calibration results via OpenCV `FileStorage`.

## Tech Stack

- C++17
- Qt Widgets (Qt5/Qt6 compatible)
- OpenCV (`core`, `calib3d`, `imgproc`, `imgcodecs`, `videoio`)
- CMake (>= 3.16)

## Project Layout

```text
CalibraMetricDemo/
├─ application/        # executable entry
├─ GUI/                # main widget and preview widgets
├─ src/core/           # calibration engine / core manager / image manager
├─ resources/          # built-in images and video (qrc)
├─ CMakeLists.txt
└─ 简历项目描述.md
```

## Getting Started

### Prerequisites

- CMake 3.16+
- C++17 compiler (MSVC or MinGW)
- Qt5 or Qt6 (Widgets components available)
- OpenCV package built for the same toolchain as your compiler

The top-level CMake includes toolchain consistency checks (for example: blocks `MSVC + MinGW-built Qt/OpenCV` mix).

### Build (Windows Example)

```powershell
cmake -S . -B build `
  -G "Ninja" `
  -DCMAKE_BUILD_TYPE=Release `
  -DQt6_DIR="D:/Qt/6.x.x/mingw_64/lib/cmake/Qt6" `
  -DOpenCV_DIR="D:/OpenCV/build"

cmake --build build --config Release
```

### Run

```powershell
.\build\bin\CalibraMetricDemo.exe
```

On Windows, post-build steps attempt to:

- run `windeployqt` for Qt runtime deployment
- copy OpenCV runtime DLLs into `build/bin`

## Usage

1. Click `打开图片` or `打开视频`, or drag files into the window.
2. Use `使用内置图片标定` for a quick calibration demo.
3. Use `使用视频标定` for frame-by-frame sampling from video.
4. Check calibration output (RMS, focal length, principal point) from UI prompts.
5. Use `上一张 / 下一张` or keyboard `Left / Right` to navigate loaded images.

## Notes

- Default chessboard setting in current core is `8 x 6` corners, square size `20.0 mm`.
- Video calibration applies coverage/similarity filtering and caps accepted samples at `25` frames.

## License

This repository is currently for learning/demo use. Add your preferred license before publishing.
