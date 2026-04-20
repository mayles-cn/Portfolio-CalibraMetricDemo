#ifndef IMAGEMANAGER_H
#define IMAGEMANAGER_H

#include <QObject>
#include <QImage>
#include <QStringList>
#include <QSize>

#include <opencv2/core.hpp>

namespace Calibra {

/**
 * @brief 图像管理器类
 * 负责图像的加载、转换和管理
 */
class ImageManager : public QObject
{
    Q_OBJECT

public:
    explicit ImageManager(QObject *parent = nullptr);
    ~ImageManager();

    // 从文件加载图像
    QImage loadImage(const QString &filePath);
    cv::Mat loadCvImage(const QString &filePath);
    
    // 从资源加载图像
    QImage loadImageFromResource(const QString &resourcePath);
    cv::Mat loadCvImageFromResource(const QString &resourcePath);
    
    // 保存图像
    bool saveImage(const QString &filePath, const QImage &image);
    bool saveCvImage(const QString &filePath, const cv::Mat &image);
    
    // 格式转换
    static QImage cvMatToQImage(const cv::Mat &mat);
    static cv::Mat qImageToCvMat(const QImage &image);
    
    // 缩放图像
    static QImage scaleImage(const QImage &image, const QSize &targetSize, bool keepAspectRatio = true);
    static cv::Mat scaleCvImage(const cv::Mat &image, const QSize &targetSize);
    
    // 获取资源目录下的所有图像文件
    QStringList getResourceImageList() const;
    
    // 获取预定义的标定图像列表 (001.png - 007.png)
    QStringList getCalibrationImageList() const;
    
    // 获取视频路径
    QString getCalibrationVideoPath() const;

signals:
    void imageLoaded(const QString &path, const QImage &image);
    void imageLoadFailed(const QString &path, const QString &error);
    void errorOccurred(const QString &errorMessage);

private:
    class Impl;
    std::unique_ptr<Impl> d;
};

} // namespace Calibra

#endif // IMAGEMANAGER_H
