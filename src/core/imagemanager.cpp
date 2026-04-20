#include "imagemanager.h"

#include <QDebug>
#include <QFile>
#include <QFileInfo>
#include <QDir>

#include <opencv2/imgproc.hpp>
#include <opencv2/imgcodecs.hpp>

namespace Calibra {

class ImageManager::Impl
{
public:
    Impl() {}
};

ImageManager::ImageManager(QObject *parent)
    : QObject(parent)
    , d(std::make_unique<Impl>())
{
}

ImageManager::~ImageManager() = default;

QImage ImageManager::loadImage(const QString &filePath)
{
    if (!QFile::exists(filePath)) {
        emit imageLoadFailed(filePath, QStringLiteral("File not found"));
        return QImage();
    }
    
    QImage image(filePath);
    if (image.isNull()) {
        emit imageLoadFailed(filePath, QStringLiteral("Failed to load image"));
        return QImage();
    }
    
    emit imageLoaded(filePath, image);
    return image;
}

cv::Mat ImageManager::loadCvImage(const QString &filePath)
{
    if (!QFile::exists(filePath)) {
        emit imageLoadFailed(filePath, QStringLiteral("File not found"));
        return cv::Mat();
    }
    
    cv::Mat image = cv::imread(filePath.toStdString(), cv::IMREAD_COLOR);
    if (image.empty()) {
        emit imageLoadFailed(filePath, QStringLiteral("Failed to load image with OpenCV"));
        return cv::Mat();
    }
    
    return image;
}

QImage ImageManager::loadImageFromResource(const QString &resourcePath)
{
    QImage image(resourcePath);
    if (image.isNull()) {
        emit imageLoadFailed(resourcePath, QStringLiteral("Failed to load image from resource"));
        return QImage();
    }
    return image;
}

cv::Mat ImageManager::loadCvImageFromResource(const QString &resourcePath)
{
    // 从 Qt 资源加载并转换为 cv::Mat
    // 注意：cv::imread 不支持 qrc 路径，需要先用 QImage 加载再转换
    QImage qImg(resourcePath);
    if (qImg.isNull()) {
        qWarning() << "Failed to load image from resource:" << resourcePath;
        return cv::Mat();
    }
    
    // 转换为 BGR 格式（OpenCV 默认格式）
    QImage converted = qImg.convertToFormat(QImage::Format_RGB888);
    cv::Mat mat(converted.height(), converted.width(), CV_8UC3, 
                const_cast<uchar*>(converted.bits()), converted.bytesPerLine());
    
    // RGB to BGR
    cv::Mat bgrMat;
    cv::cvtColor(mat, bgrMat, cv::COLOR_RGB2BGR);
    return bgrMat.clone();
}

bool ImageManager::saveImage(const QString &filePath, const QImage &image)
{
    if (image.isNull()) {
        emit errorOccurred(QStringLiteral("Cannot save null image"));
        return false;
    }
    
    bool success = image.save(filePath);
    if (!success) {
        emit errorOccurred(QStringLiteral("Failed to save image to: %1").arg(filePath));
    }
    return success;
}

bool ImageManager::saveCvImage(const QString &filePath, const cv::Mat &image)
{
    if (image.empty()) {
        emit errorOccurred(QStringLiteral("Cannot save empty image"));
        return false;
    }
    
    bool success = cv::imwrite(filePath.toStdString(), image);
    if (!success) {
        emit errorOccurred(QStringLiteral("Failed to save image to: %1").arg(filePath));
    }
    return success;
}

QImage ImageManager::cvMatToQImage(const cv::Mat &mat)
{
    if (mat.empty()) {
        return QImage();
    }
    
    // 8-bit, 3 channel (BGR)
    if (mat.type() == CV_8UC3) {
        QImage image(mat.data, mat.cols, mat.rows, static_cast<int>(mat.step), QImage::Format_BGR888);
        return image.copy();  // 深拷贝
    }
    
    // 8-bit, 4 channel (BGRA)
    if (mat.type() == CV_8UC4) {
        QImage image(mat.data, mat.cols, mat.rows, static_cast<int>(mat.step), QImage::Format_ARGB32);
        return image.copy();
    }
    
    // 8-bit, 1 channel (Grayscale)
    if (mat.type() == CV_8UC1) {
        QImage image(mat.data, mat.cols, mat.rows, static_cast<int>(mat.step), QImage::Format_Grayscale8);
        return image.copy();
    }
    
    // 其他格式转换为 RGB888
    cv::Mat converted;
    if (mat.channels() == 3) {
        cv::cvtColor(mat, converted, cv::COLOR_BGR2RGB);
        QImage image(converted.data, converted.cols, converted.rows, 
                     static_cast<int>(converted.step), QImage::Format_RGB888);
        return image.copy();
    } else if (mat.channels() == 4) {
        cv::cvtColor(mat, converted, cv::COLOR_BGRA2RGBA);
        QImage image(converted.data, converted.cols, converted.rows,
                     static_cast<int>(converted.step), QImage::Format_RGBA8888);
        return image.copy();
    }
    
    return QImage();
}

cv::Mat ImageManager::qImageToCvMat(const QImage &image)
{
    if (image.isNull()) {
        return cv::Mat();
    }
    
    switch (image.format()) {
    case QImage::Format_RGB888:
        return cv::Mat(image.height(), image.width(), CV_8UC3, const_cast<uchar*>(image.bits()), 
                       static_cast<size_t>(image.bytesPerLine()));
    
    case QImage::Format_ARGB32:
    case QImage::Format_RGB32:
        return cv::Mat(image.height(), image.width(), CV_8UC4, const_cast<uchar*>(image.bits()),
                       static_cast<size_t>(image.bytesPerLine()));
    
    case QImage::Format_ARGB32_Premultiplied:
        return cv::Mat(image.height(), image.width(), CV_8UC4, const_cast<uchar*>(image.bits()),
                       static_cast<size_t>(image.bytesPerLine()));
    
    case QImage::Format_RGBA8888:
        return cv::Mat(image.height(), image.width(), CV_8UC4, const_cast<uchar*>(image.bits()),
                       static_cast<size_t>(image.bytesPerLine()));
    
    case QImage::Format_BGR888:
        return cv::Mat(image.height(), image.width(), CV_8UC3, const_cast<uchar*>(image.bits()),
                       static_cast<size_t>(image.bytesPerLine()));
    
    case QImage::Format_Grayscale8:
    case QImage::Format_Alpha8:
        return cv::Mat(image.height(), image.width(), CV_8UC1, const_cast<uchar*>(image.bits()),
                       static_cast<size_t>(image.bytesPerLine()));
    
    default:
        // 转换为 RGB888
        QImage converted = image.convertToFormat(QImage::Format_RGB888);
        return cv::Mat(converted.height(), converted.width(), CV_8UC3, 
                       const_cast<uchar*>(converted.bits()),
                       static_cast<size_t>(converted.bytesPerLine())).clone();
    }
}

QImage ImageManager::scaleImage(const QImage &image, const QSize &targetSize, bool keepAspectRatio)
{
    if (image.isNull() || targetSize.isEmpty()) {
        return image;
    }
    
    Qt::AspectRatioMode aspectMode = keepAspectRatio ? Qt::KeepAspectRatio : Qt::IgnoreAspectRatio;
    return image.scaled(targetSize, aspectMode, Qt::SmoothTransformation);
}

cv::Mat ImageManager::scaleCvImage(const cv::Mat &image, const QSize &targetSize)
{
    if (image.empty() || targetSize.isEmpty()) {
        return image.clone();
    }
    
    cv::Mat resized;
    cv::resize(image, resized, cv::Size(targetSize.width(), targetSize.height()), 
               0, 0, cv::INTER_LINEAR);
    return resized;
}

QStringList ImageManager::getResourceImageList() const
{
    QStringList images;
    images << QStringLiteral(":/images/001.png")
           << QStringLiteral(":/images/002.png")
           << QStringLiteral(":/images/003.png")
           << QStringLiteral(":/images/004.png")
           << QStringLiteral(":/images/005.png")
           << QStringLiteral(":/images/006.png")
           << QStringLiteral(":/images/007.png")
           << QStringLiteral(":/images/008.png")
           << QStringLiteral(":/images/main.png");
    return images;
}

QStringList ImageManager::getCalibrationImageList() const
{
    QStringList images;
    images << QStringLiteral(":/images/001.png")
           << QStringLiteral(":/images/002.png")
           << QStringLiteral(":/images/003.png")
           << QStringLiteral(":/images/004.png")
           << QStringLiteral(":/images/005.png")
           << QStringLiteral(":/images/006.png")
           << QStringLiteral(":/images/007.png")
           << QStringLiteral(":/images/008.png");
    return images;
}

QString ImageManager::getCalibrationVideoPath() const
{
    return QStringLiteral(":/videos/001.mp4");
}

} // namespace Calibra
