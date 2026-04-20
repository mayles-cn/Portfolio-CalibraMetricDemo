#include "calibrationengine.h"

#include <QDebug>
#include <QFile>
#include <QFileInfo>
#include <QDateTime>
#include <QTemporaryFile>
#include <QDir>

#include <opencv2/imgproc.hpp>
#include <opencv2/imgcodecs.hpp>
#include <opencv2/videoio.hpp>
#include <opencv2/highgui.hpp>
#include <algorithm>
#include <memory>
#include <array>
#include <cmath>
#include <limits>

namespace Calibra {
namespace {

QString normalizeResourcePath(const QString &path)
{
    if (path.startsWith(QStringLiteral("qrc:/"))) {
        return QStringLiteral(":/") + path.mid(5);
    }
    return path;
}

bool openVideoCapture(const QString &videoPath,
                      cv::VideoCapture &capture,
                      std::unique_ptr<QTemporaryFile> &tempVideoFile,
                      QString &errorMessage)
{
    const QString resolvedPath = normalizeResourcePath(videoPath);
    QString openPath = resolvedPath;

    if (resolvedPath.startsWith(QStringLiteral(":/"))) {
        QFile resourceFile(resolvedPath);
        if (!resourceFile.open(QIODevice::ReadOnly)) {
            errorMessage = QStringLiteral("Failed to open built-in video resource: %1").arg(videoPath);
            return false;
        }

        tempVideoFile = std::make_unique<QTemporaryFile>(
            QDir::tempPath() + QStringLiteral("/CalibraVideoCalibration_XXXXXX.mp4")
        );
        tempVideoFile->setAutoRemove(true);
        if (!tempVideoFile->open()) {
            errorMessage = QStringLiteral("Failed to create temporary video file");
            return false;
        }

        const QByteArray videoBytes = resourceFile.readAll();
        if (videoBytes.isEmpty()) {
            errorMessage = QStringLiteral("Built-in video resource is empty: %1").arg(videoPath);
            return false;
        }

        if (tempVideoFile->write(videoBytes) != videoBytes.size()) {
            errorMessage = QStringLiteral("Failed to write temporary video file");
            return false;
        }
        tempVideoFile->flush();
        openPath = tempVideoFile->fileName();
    } else if (!QFile::exists(resolvedPath)) {
        errorMessage = QStringLiteral("Video file not found: %1").arg(videoPath);
        return false;
    }

    capture.open(openPath.toStdString());
    if (!capture.isOpened()) {
        errorMessage = QStringLiteral("Failed to open video: %1").arg(videoPath);
        return false;
    }

    return true;
}

cv::Point toIntPoint(const cv::Point2f &pt)
{
    return cv::Point(cvRound(pt.x), cvRound(pt.y));
}

void drawChessboardOverlay(cv::Mat &image,
                           const std::vector<cv::Point2f> &corners,
                           int cols,
                           int rows)
{
    if (image.empty() || cols < 2 || rows < 2 || static_cast<int>(corners.size()) < cols * rows) {
        return;
    }

    cv::Mat overlay = image.clone();
    const cv::Scalar darkColor(24, 24, 24);
    const cv::Scalar lightColor(236, 236, 236);
    const cv::Scalar edgeColor(0, 170, 255);

    for (int y = 0; y < rows - 1; ++y) {
        for (int x = 0; x < cols - 1; ++x) {
            const int idx00 = y * cols + x;
            const int idx10 = idx00 + 1;
            const int idx01 = idx00 + cols;
            const int idx11 = idx01 + 1;

            std::vector<cv::Point> quad{
                toIntPoint(corners[idx00]),
                toIntPoint(corners[idx10]),
                toIntPoint(corners[idx11]),
                toIntPoint(corners[idx01])
            };
            const cv::Scalar fillColor = ((x + y) % 2 == 0) ? darkColor : lightColor;
            cv::fillConvexPoly(overlay, quad, fillColor, cv::LINE_AA);
            const std::vector<std::vector<cv::Point>> contour{quad};
            cv::polylines(overlay, contour, true, edgeColor, 1, cv::LINE_AA);
        }
    }

    cv::addWeighted(overlay, 0.42, image, 0.58, 0.0, image);
}

double cornerCoverageRatio(const std::vector<cv::Point2f> &corners, const cv::Size &imageSize)
{
    if (corners.empty() || imageSize.width <= 0 || imageSize.height <= 0) {
        return 0.0;
    }

    float minX = corners.front().x;
    float maxX = corners.front().x;
    float minY = corners.front().y;
    float maxY = corners.front().y;
    for (const cv::Point2f &pt : corners) {
        minX = std::min(minX, pt.x);
        maxX = std::max(maxX, pt.x);
        minY = std::min(minY, pt.y);
        maxY = std::max(maxY, pt.y);
    }

    const double w = std::max(0.0f, maxX - minX);
    const double h = std::max(0.0f, maxY - minY);
    const double area = w * h;
    const double imageArea = static_cast<double>(imageSize.width) * imageSize.height;
    if (imageArea <= 0.0) {
        return 0.0;
    }
    return area / imageArea;
}

double meanCornerDistance(const std::vector<cv::Point2f> &a, const std::vector<cv::Point2f> &b)
{
    if (a.size() != b.size() || a.empty()) {
        return std::numeric_limits<double>::infinity();
    }

    double total = 0.0;
    for (size_t i = 0; i < a.size(); ++i) {
        total += cv::norm(a[i] - b[i]);
    }
    return total / static_cast<double>(a.size());
}

CalibrationResult solveCalibrationFromSamples(const std::vector<std::vector<cv::Point3f>> &objectPoints,
                                              const std::vector<std::vector<cv::Point2f>> &imagePoints,
                                              const std::vector<cv::Size> &imageSizes)
{
    CalibrationResult result;
    if (objectPoints.size() < 3 || imagePoints.size() < 3 || imageSizes.empty()) {
        result.errorMessage = QStringLiteral("At least 3 valid calibration samples are required");
        return result;
    }

    cv::Mat cameraMatrix = cv::Mat::eye(3, 3, CV_64F);
    cv::Mat distCoeffs = cv::Mat::zeros(8, 1, CV_64F);
    std::vector<cv::Mat> rvecs, tvecs;

    result.rms = cv::calibrateCamera(objectPoints, imagePoints,
                                     imageSizes.front(), cameraMatrix, distCoeffs,
                                     rvecs, tvecs,
                                     cv::CALIB_FIX_K4 | cv::CALIB_FIX_K5 | cv::CALIB_FIX_K6);

    if (!std::isfinite(result.rms)) {
        result.errorMessage = QStringLiteral("Calibration failed with non-finite RMS");
        return result;
    }

    result.success = true;
    result.cameraMatrix = cameraMatrix;
    result.distCoeffs = distCoeffs;
    result.rvecs = rvecs;
    result.tvecs = tvecs;
    result.imageSize = QSize(imageSizes.front().width, imageSizes.front().height);
    return result;
}

std::array<cv::Point2f, 4> orderQuad(const std::vector<cv::Point2f> &pts)
{
    std::array<cv::Point2f, 4> ordered{};
    if (pts.size() != 4) {
        return ordered;
    }

    std::vector<cv::Point2f> points = pts;
    std::sort(points.begin(), points.end(), [](const cv::Point2f &a, const cv::Point2f &b) {
        return a.y < b.y;
    });

    cv::Point2f topLeft = points[0].x < points[1].x ? points[0] : points[1];
    cv::Point2f topRight = points[0].x < points[1].x ? points[1] : points[0];
    cv::Point2f bottomLeft = points[2].x < points[3].x ? points[2] : points[3];
    cv::Point2f bottomRight = points[2].x < points[3].x ? points[3] : points[2];

    ordered[0] = topLeft;
    ordered[1] = topRight;
    ordered[2] = bottomRight;
    ordered[3] = bottomLeft;
    return ordered;
}

bool detectLineGridCorners(const cv::Mat &gray,
                           int cornersX,
                           int cornersY,
                           std::vector<cv::Point2f> &corners)
{
    corners.clear();
    if (gray.empty() || cornersX < 2 || cornersY < 2) {
        return false;
    }

    cv::Mat mask;
    cv::adaptiveThreshold(
        gray,
        mask,
        255,
        cv::ADAPTIVE_THRESH_GAUSSIAN_C,
        cv::THRESH_BINARY_INV,
        31,
        8
    );
    cv::morphologyEx(mask, mask, cv::MORPH_CLOSE, cv::getStructuringElement(cv::MORPH_RECT, cv::Size(3, 3)));

    std::vector<std::vector<cv::Point>> contours;
    cv::findContours(mask, contours, cv::RETR_LIST, cv::CHAIN_APPROX_SIMPLE);
    if (contours.empty()) {
        return false;
    }

    const double imageArea = static_cast<double>(gray.cols) * gray.rows;
    double bestScore = -1.0;
    std::vector<cv::Point2f> bestCorners;

    const std::vector<cv::Point2f> canonicalQuad = {
        cv::Point2f(0.0f, 0.0f),
        cv::Point2f(static_cast<float>(cornersX - 1), 0.0f),
        cv::Point2f(static_cast<float>(cornersX - 1), static_cast<float>(cornersY - 1)),
        cv::Point2f(0.0f, static_cast<float>(cornersY - 1))
    };

    for (const auto &contour : contours) {
        const double area = cv::contourArea(contour);
        if (area < imageArea * 0.01 || area > imageArea * 0.95) {
            continue;
        }

        const double perimeter = cv::arcLength(contour, true);
        std::vector<cv::Point> approx;
        cv::approxPolyDP(contour, approx, 0.02 * perimeter, true);
        if (approx.size() != 4 || !cv::isContourConvex(approx)) {
            continue;
        }

        std::vector<cv::Point2f> quad(4);
        for (int i = 0; i < 4; ++i) {
            quad[i] = cv::Point2f(static_cast<float>(approx[i].x), static_cast<float>(approx[i].y));
        }

        const std::array<cv::Point2f, 4> orderedQuad = orderQuad(quad);
        std::vector<cv::Point2f> targetQuad(orderedQuad.begin(), orderedQuad.end());
        cv::Mat homography = cv::findHomography(canonicalQuad, targetQuad);
        if (homography.empty()) {
            continue;
        }

        std::vector<cv::Point2f> candidatePoints;
        candidatePoints.reserve(cornersX * cornersY);
        for (int y = 0; y < cornersY; ++y) {
            for (int x = 0; x < cornersX; ++x) {
                candidatePoints.emplace_back(static_cast<float>(x), static_cast<float>(y));
            }
        }
        cv::perspectiveTransform(candidatePoints, candidatePoints, homography);

        double darknessScore = 0.0;
        int validPointCount = 0;
        for (const auto &pt : candidatePoints) {
            const int px = static_cast<int>(std::round(pt.x));
            const int py = static_cast<int>(std::round(pt.y));
            if (px < 1 || py < 1 || px >= mask.cols - 1 || py >= mask.rows - 1) {
                continue;
            }

            const cv::Rect roi(px - 1, py - 1, 3, 3);
            const cv::Scalar meanValue = cv::mean(mask(roi));
            darknessScore += meanValue[0];
            validPointCount++;
        }

        if (validPointCount < cornersX * cornersY * 0.8) {
            continue;
        }

        const double meanDarkness = darknessScore / validPointCount;
        const double combinedScore = meanDarkness + area * 0.0001;
        if (combinedScore > bestScore) {
            bestScore = combinedScore;
            bestCorners = candidatePoints;
        }
    }

    if (bestCorners.size() != static_cast<size_t>(cornersX * cornersY)) {
        return false;
    }

    corners = bestCorners;
    return true;
}

} // namespace

class CalibrationEngine::Impl
{
public:
    Impl() : cornersX(9), cornersY(6), squareSizeMm(20.0) {}
    
    int cornersX;
    int cornersY;
    double squareSizeMm;
    
    std::vector<std::vector<cv::Point3f>> objectPoints;
    std::vector<std::vector<cv::Point2f>> imagePoints;
    std::vector<cv::Size> imageSizes;
};

CalibrationEngine::CalibrationEngine(QObject *parent)
    : QObject(parent)
    , d(std::make_unique<Impl>())
{
}

CalibrationEngine::~CalibrationEngine() = default;

void CalibrationEngine::setChessboardSize(int cornersX, int cornersY)
{
    d->cornersX = cornersX;
    d->cornersY = cornersY;
    qDebug() << "Chessboard size set to:" << cornersX << "x" << cornersY;
}

void CalibrationEngine::setSquareSize(double sizeMm)
{
    d->squareSizeMm = sizeMm;
    qDebug() << "Square size set to:" << sizeMm << "mm";
}

QSize CalibrationEngine::chessboardSize() const
{
    return QSize(d->cornersX, d->cornersY);
}

double CalibrationEngine::squareSize() const
{
    return d->squareSizeMm;
}

std::vector<cv::Point3f> CalibrationEngine::prepareObjectPoints() const
{
    std::vector<cv::Point3f> objPts;
    for (int i = 0; i < d->cornersY; ++i) {
        for (int j = 0; j < d->cornersX; ++j) {
            objPts.emplace_back(j * d->squareSizeMm, i * d->squareSizeMm, 0);
        }
    }
    return objPts;
}

CornerDetectionResult CalibrationEngine::detectCorners(const QString &imagePath)
{
    CornerDetectionResult result;
    result.imagePath = imagePath;
    
    cv::Mat image;

    QString resolvedPath = imagePath;
    if (resolvedPath.startsWith(QStringLiteral("qrc:/"))) {
        resolvedPath = QStringLiteral(":/") + resolvedPath.mid(5);
    }

    // 资源路径用 QImage 读取；磁盘路径优先 OpenCV，失败后回退到 QImage（兼容特殊路径编码）
    const bool isResourcePath = resolvedPath.startsWith(QStringLiteral(":/"));
    if (!isResourcePath && !QFile::exists(resolvedPath)) {
        result.errorMessage = QStringLiteral("Image file not found: %1").arg(imagePath);
        emit errorOccurred(result.errorMessage);
        return result;
    }

    if (!isResourcePath) {
        image = cv::imread(resolvedPath.toStdString(), cv::IMREAD_COLOR);
    }

    if (isResourcePath || image.empty()) {
        QImage qImg(resolvedPath);
        if (qImg.isNull()) {
            result.errorMessage = isResourcePath
                ? QStringLiteral("Failed to load image from resource: %1").arg(imagePath)
                : QStringLiteral("Failed to load image: %1").arg(imagePath);
            emit errorOccurred(result.errorMessage);
            return result;
        }

        QImage converted = qImg.convertToFormat(QImage::Format_RGB888);
        cv::Mat mat(converted.height(), converted.width(), CV_8UC3,
                    const_cast<uchar*>(converted.bits()), converted.bytesPerLine());
        cv::cvtColor(mat, image, cv::COLOR_RGB2BGR);
    }
    
    return detectCorners(image);
}

CornerDetectionResult CalibrationEngine::detectCorners(const cv::Mat &image)
{
    CornerDetectionResult result;
    
    if (image.empty()) {
        result.errorMessage = QStringLiteral("Empty image provided");
        emit errorOccurred(result.errorMessage);
        return result;
    }
    
    cv::Mat displayImage;
    cv::Mat gray;

    if (image.channels() == 1) {
        if (image.depth() == CV_8U) {
            gray = image.clone();
        } else {
            image.convertTo(gray, CV_8U);
        }
        cv::cvtColor(gray, displayImage, cv::COLOR_GRAY2BGR);
    } else if (image.channels() == 3) {
        if (image.depth() == CV_8U) {
            displayImage = image.clone();
        } else {
            image.convertTo(displayImage, CV_8U);
        }
        cv::cvtColor(displayImage, gray, cv::COLOR_BGR2GRAY);
    } else if (image.channels() == 4) {
        cv::Mat bgra;
        if (image.depth() == CV_8U) {
            bgra = image.clone();
        } else {
            image.convertTo(bgra, CV_8U);
        }
        cv::cvtColor(bgra, displayImage, cv::COLOR_BGRA2BGR);
        cv::cvtColor(bgra, gray, cv::COLOR_BGRA2GRAY);
    } else {
        result.errorMessage = QStringLiteral("Unsupported image format");
        emit errorOccurred(result.errorMessage);
        return result;
    }

    result.image = displayImage.clone();
    
    cv::Size patternSize(d->cornersX, d->cornersY);
    const int classicFlags = cv::CALIB_CB_ADAPTIVE_THRESH | cv::CALIB_CB_NORMALIZE_IMAGE;
    result.found = cv::findChessboardCorners(gray, patternSize, result.corners, classicFlags);

    // 经典检测失败时回退到 SB 算法，提升强透视/轻模糊场景下的稳定性
    if (!result.found) {
        result.found = cv::findChessboardCornersSB(
            gray,
            patternSize,
            result.corners,
            cv::CALIB_CB_EXHAUSTIVE | cv::CALIB_CB_ACCURACY
        );
    }

    // 对手绘网格线标定板进行回退检测（按规则网格交点估计）
    if (!result.found) {
        result.found = detectLineGridCorners(gray, d->cornersX, d->cornersY, result.corners);
    }
    
    if (result.found) {
        bool allCornersValid = true;
        for (const cv::Point2f &pt : result.corners) {
            const bool finite = std::isfinite(pt.x) && std::isfinite(pt.y);
            const bool inRange = pt.x >= 0.0f && pt.y >= 0.0f &&
                                 pt.x < static_cast<float>(gray.cols) &&
                                 pt.y < static_cast<float>(gray.rows);
            if (!finite || !inRange) {
                allCornersValid = false;
                break;
            }
        }

        // 亚像素级角点精确化（仅对合法角点执行，避免 OpenCV 断言崩溃）
        if (allCornersValid) {
            try {
                cv::cornerSubPix(gray, result.corners, cv::Size(11, 11), cv::Size(-1, -1),
                                 cv::TermCriteria(cv::TermCriteria::EPS + cv::TermCriteria::MAX_ITER, 30, 0.1));
            } catch (const cv::Exception &e) {
                qWarning() << "cornerSubPix failed, keep coarse corners:" << e.what();
            }
        } else {
            qWarning() << "Detected corners out of image bounds, skip sub-pixel refinement";
        }
        
        // 绘制角点
        result.image = drawCorners(displayImage, result.corners);
        
        qDebug() << "Corners detected:" << result.corners.size();
    } else {
        result.errorMessage = QStringLiteral("Failed to find chessboard corners");
        qWarning() << result.errorMessage;
    }
    
    return result;
}

CalibrationResult CalibrationEngine::calibrateFromImages(const QStringList &imagePaths)
{
    CalibrationResult result;
    
    if (imagePaths.isEmpty()) {
        result.errorMessage = QStringLiteral("No images provided");
        emit errorOccurred(result.errorMessage);
        return result;
    }
    
    clear();
    
    int total = imagePaths.size();
    int successCount = 0;
    
    for (int i = 0; i < total; ++i) {
        const QString &path = imagePaths[i];
        emit calibrationProgress(i + 1, total);
        
        CornerDetectionResult cornerResult = detectCorners(path);
        emit cornerDetectionProgress(i + 1, total, cornerResult.found);
        
        if (cornerResult.found) {
            d->objectPoints.push_back(prepareObjectPoints());
            d->imagePoints.push_back(cornerResult.corners);
            d->imageSizes.push_back(cornerResult.image.size());
            successCount++;
        }
    }
    
    if (successCount < 3) {
        result.errorMessage = QStringLiteral("At least 3 images with detected corners are required, found %1").arg(successCount);
        emit errorOccurred(result.errorMessage);
        return result;
    }
    
    qDebug() << "Processing calibration with" << successCount << "valid images";

    // 图片与视频统一走同一套标定求解流程
    result = solveCalibrationFromSamples(d->objectPoints, d->imagePoints, d->imageSizes);
    if (!result.success) {
        emit errorOccurred(result.errorMessage);
        return result;
    }

    qDebug() << "Calibration completed with RMS error:" << result.rms;
    qDebug() << "Focal length:" << result.focalLengthX() << "," << result.focalLengthY();
    qDebug() << "Principal point:" << result.principalPointX() << "," << result.principalPointY();
    
    emit calibrationCompleted(result);
    return result;
}

CalibrationResult CalibrationEngine::calibrateFromVideo(const QString &videoPath, int frameInterval)
{
    CalibrationResult result;
    cv::VideoCapture capture;
    std::unique_ptr<QTemporaryFile> tempVideoFile;
    QString openError;
    if (!openVideoCapture(videoPath, capture, tempVideoFile, openError)) {
        result.errorMessage = openError;
        emit errorOccurred(result.errorMessage);
        return result;
    }

    clear();

    const double fps = capture.get(cv::CAP_PROP_FPS);
    const int fpsBasedInterval = (fps > 0.0 && fps <= 240.0)
        ? std::max(1, static_cast<int>(std::round(fps / 4.0)))
        : 1;
    const int effectiveInterval = std::max(frameInterval, fpsBasedInterval);
    const int maxAcceptedSamples = 25;
    int frameIndex = 0;
    int processedCount = 0;
    int successCount = 0;
    int skippedBySimilarity = 0;
    int skippedByCoverage = 0;
    const int totalFrames = static_cast<int>(capture.get(cv::CAP_PROP_FRAME_COUNT));
    const int totalSamples = totalFrames > 0
        ? std::max(1, (totalFrames + effectiveInterval - 1) / effectiveInterval)
        : 100;
    std::vector<cv::Point2f> lastAcceptedCorners;

    cv::Mat frame;
    while (capture.read(frame)) {
        frameIndex++;
        if (((frameIndex - 1) % effectiveInterval) != 0) {
            continue;
        }

        processedCount++;
        emit calibrationProgress(processedCount, totalSamples);

        CornerDetectionResult cornerResult = detectCorners(frame);
        emit cornerDetectionProgress(processedCount, totalSamples, cornerResult.found);

        if (cornerResult.found) {
            const double coverage = cornerCoverageRatio(cornerResult.corners, frame.size());
            if (coverage < 0.05) {
                skippedByCoverage++;
                continue;
            }

            if (!lastAcceptedCorners.empty()) {
                const double avgMove = meanCornerDistance(cornerResult.corners, lastAcceptedCorners);
                const double minMove = std::max(5.0, std::min(frame.cols, frame.rows) * 0.03);
                if (std::isfinite(avgMove) && avgMove < minMove) {
                    skippedBySimilarity++;
                    continue;
                }
            }

            d->objectPoints.push_back(prepareObjectPoints());
            d->imagePoints.push_back(cornerResult.corners);
            d->imageSizes.push_back(frame.size());
            lastAcceptedCorners = cornerResult.corners;
            successCount++;

            if (successCount >= maxAcceptedSamples) {
                break;
            }
        }
    }

    capture.release();

    qDebug() << "Video stream processed" << processedCount
             << "sampled frames from" << frameIndex
             << "total frames, accepted corners" << successCount
             << "skippedByCoverage" << skippedByCoverage
             << "skippedBySimilarity" << skippedBySimilarity;

    if (successCount < 3) {
        result.errorMessage = QStringLiteral(
            "At least 3 frames with detected corners are required, found %1 (processed %2 sampled frames from %3 total frames)"
        ).arg(successCount).arg(processedCount).arg(frameIndex);
        emit errorOccurred(result.errorMessage);
        return result;
    }

    qDebug() << "Processing calibration with" << successCount
             << "valid frames from video, sampledFrames" << processedCount
             << "totalFrames" << totalFrames;

    // 与图片标定保持一致的求解逻辑
    result = solveCalibrationFromSamples(d->objectPoints, d->imagePoints, d->imageSizes);
    if (!result.success) {
        emit errorOccurred(result.errorMessage);
        return result;
    }

    qDebug() << "Video calibration completed with RMS error:" << result.rms;
    
    emit calibrationCompleted(result);
    return result;
}

void CalibrationEngine::clear()
{
    d->objectPoints.clear();
    d->imagePoints.clear();
    d->imageSizes.clear();
    qDebug() << "Calibration data cleared";
}

int CalibrationEngine::detectedImageCount() const
{
    return static_cast<int>(d->imagePoints.size());
}

cv::Mat CalibrationEngine::drawCorners(const cv::Mat &image, const std::vector<cv::Point2f> &corners)
{
    cv::Mat result = image.clone();
    if (corners.empty()) {
        return result;
    }

    const int minDim = std::min(result.cols, result.rows);
    const int pointRadius = std::max(3, minDim / 260);

    drawChessboardOverlay(result, corners, d->cornersX, d->cornersY);

    // 角点高亮
    for (const cv::Point2f &pt : corners) {
        cv::circle(result, pt, pointRadius + 1, cv::Scalar(0, 90, 255), cv::FILLED, cv::LINE_AA);
        cv::circle(result, pt, pointRadius - 1, cv::Scalar(250, 250, 250), cv::FILLED, cv::LINE_AA);
    }

    // 起点与终点强调
    cv::circle(result, corners.front(), pointRadius + 3, cv::Scalar(0, 255, 120), cv::FILLED, cv::LINE_AA);
    cv::circle(result, corners.back(), pointRadius + 3, cv::Scalar(255, 120, 0), cv::FILLED, cv::LINE_AA);

    // 顶部信息条
    const cv::Rect banner(10, 10, std::min(result.cols - 20, 260), 36);
    cv::rectangle(result, banner, cv::Scalar(20, 20, 20), cv::FILLED);
    cv::rectangle(result, banner, cv::Scalar(0, 170, 255), 2, cv::LINE_AA);
    cv::putText(result,
                cv::format("Corners: %d", static_cast<int>(corners.size())),
                cv::Point(banner.x + 10, banner.y + 24),
                cv::FONT_HERSHEY_SIMPLEX,
                0.65,
                cv::Scalar(210, 240, 255),
                2,
                cv::LINE_AA);
    return result;
}

bool CalibrationEngine::saveCalibrationResult(const QString &filePath, const CalibrationResult &result)
{
    if (!result.success) {
        emit errorOccurred(QStringLiteral("Cannot save unsuccessful calibration result"));
        return false;
    }
    
    cv::FileStorage fs(filePath.toStdString(), cv::FileStorage::WRITE);
    if (!fs.isOpened()) {
        emit errorOccurred(QStringLiteral("Failed to open file for writing: %1").arg(filePath));
        return false;
    }
    
    fs << "calibration_date" << QDateTime::currentDateTime().toString(Qt::ISODate).toStdString();
    fs << "rms_error" << result.rms;
    fs << "camera_matrix" << result.cameraMatrix;
    fs << "distortion_coefficients" << result.distCoeffs;
    fs << "image_width" << result.imageSize.width();
    fs << "image_height" << result.imageSize.height();
    
    fs.release();
    
    qDebug() << "Calibration result saved to:" << filePath;
    return true;
}

CalibrationResult CalibrationEngine::loadCalibrationResult(const QString &filePath)
{
    CalibrationResult result;
    
    if (!QFile::exists(filePath)) {
        result.errorMessage = QStringLiteral("Calibration file not found: %1").arg(filePath);
        emit errorOccurred(result.errorMessage);
        return result;
    }
    
    cv::FileStorage fs(filePath.toStdString(), cv::FileStorage::READ);
    if (!fs.isOpened()) {
        result.errorMessage = QStringLiteral("Failed to open calibration file: %1").arg(filePath);
        emit errorOccurred(result.errorMessage);
        return result;
    }
    
    fs["rms_error"] >> result.rms;
    fs["camera_matrix"] >> result.cameraMatrix;
    fs["distortion_coefficients"] >> result.distCoeffs;
    
    int width, height;
    fs["image_width"] >> width;
    fs["image_height"] >> height;
    result.imageSize = QSize(width, height);
    
    fs.release();
    
    result.success = true;
    qDebug() << "Calibration result loaded from:" << filePath;
    
    return result;
}

cv::Mat CalibrationEngine::undistortImage(const cv::Mat &image, const CalibrationResult &calibResult)
{
    if (!calibResult.success || image.empty()) {
        return image.clone();
    }
    
    cv::Mat undistorted;
    cv::undistort(image, undistorted, calibResult.cameraMatrix, calibResult.distCoeffs);
    
    return undistorted;
}

} // namespace Calibra
