#ifndef CALIBRATIONENGINE_H
#define CALIBRATIONENGINE_H

#include <QObject>
#include <QImage>
#include <QVector>
#include <QString>
#include <QSize>

#include <opencv2/core.hpp>
#include <opencv2/calib3d.hpp>

namespace Calibra {

/**
 * @brief 标定结果结构体
 */
struct CalibrationResult
{
    bool success = false;
    double rms = 0.0;                              // 重投影误差
    cv::Mat cameraMatrix;                          // 相机内参矩阵
    cv::Mat distCoeffs;                            // 畸变系数
    std::vector<cv::Mat> rvecs;                    // 旋转向量
    std::vector<cv::Mat> tvecs;                    // 平移向量
    QSize imageSize;                               // 图像尺寸
    QString errorMessage;                          // 错误信息
    
    // 获取焦距
    double focalLengthX() const { return cameraMatrix.at<double>(0, 0); }
    double focalLengthY() const { return cameraMatrix.at<double>(1, 1); }
    
    // 获取主点
    double principalPointX() const { return cameraMatrix.at<double>(0, 2); }
    double principalPointY() const { return cameraMatrix.at<double>(1, 2); }
};

/**
 * @brief 检测到的角点信息
 */
struct CornerDetectionResult
{
    bool found = false;
    std::vector<cv::Point2f> corners;
    cv::Mat image;
    QString imagePath;
    QString errorMessage;
};

/**
 * @brief 标定引擎类
 * 负责执行相机标定的核心算法
 */
class CalibrationEngine : public QObject
{
    Q_OBJECT

public:
    explicit CalibrationEngine(QObject *parent = nullptr);
    ~CalibrationEngine();

    // 设置棋盘格参数
    void setChessboardSize(int cornersX, int cornersY);
    void setSquareSize(double sizeMm);  // 方格尺寸（毫米）
    
    // 获取棋盘格参数
    QSize chessboardSize() const;
    double squareSize() const;
    
    // 从单张图片检测角点
    CornerDetectionResult detectCorners(const QString &imagePath);
    CornerDetectionResult detectCorners(const cv::Mat &image);
    
    // 从图片列表执行标定
    CalibrationResult calibrateFromImages(const QStringList &imagePaths);
    
    // 从视频执行标定
    CalibrationResult calibrateFromVideo(const QString &videoPath, int frameInterval = 1);
    
    // 清除所有数据
    void clear();
    
    // 获取已检测的角点数量
    int detectedImageCount() const;
    
    // 保存标定结果到文件
    bool saveCalibrationResult(const QString &filePath, const CalibrationResult &result);
    
    // 从文件加载标定结果
    CalibrationResult loadCalibrationResult(const QString &filePath);
    
    // 使用标定结果校正图像
    cv::Mat undistortImage(const cv::Mat &image, const CalibrationResult &calibResult);

signals:
    // 角点检测进度
    void cornerDetectionProgress(int current, int total, bool found);
    
    // 标定进度
    void calibrationProgress(int current, int total);
    
    // 标定完成
    void calibrationCompleted(const CalibrationResult &result);
    
    // 错误信号
    void errorOccurred(const QString &errorMessage);

private:
    // 准备对象点（3D 坐标）
    std::vector<cv::Point3f> prepareObjectPoints() const;
    
    // 绘制角点
    cv::Mat drawCorners(const cv::Mat &image, const std::vector<cv::Point2f> &corners);
    
    class Impl;
    std::unique_ptr<Impl> d;
};

} // namespace Calibra

#endif // CALIBRATIONENGINE_H
