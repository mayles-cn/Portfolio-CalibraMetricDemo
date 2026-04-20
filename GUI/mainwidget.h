#ifndef MAINWIDGET_H
#define MAINWIDGET_H

#include <QWidget>
#include <QScopedPointer>

#include "calibrationengine.h"

QT_BEGIN_NAMESPACE
class QLabel;
class QStackedWidget;
QT_END_NAMESPACE

namespace Calibra {

// 前向声明
class PreviewWidget;

/**
 * @brief 主窗口部件类
 * 相机标定工具主界面
 */
class MainWidget : public QWidget
{
    Q_OBJECT

public:
    explicit MainWidget(QWidget *parent = nullptr);
    ~MainWidget();

    // 初始化界面
    bool initialize();

public slots:
    // 显示状态消息
    void showStatusMessage(const QString &message, int timeout = 3000);

    // 打开图片
    void openImage();
    
    // 打开视频
    void openVideo();
    
    // 使用内置图片标定
    void calibrateWithBuiltInImages();
    
    // 使用视频标定
    void calibrateWithVideo();
    void showPreviousImage();
    void showNextImage();

signals:
    // 关闭请求信号
    void closeRequested();

protected:
    void closeEvent(QCloseEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dropEvent(QDropEvent *event) override;

private slots:
    void onCalibrationCompleted(const CalibrationResult &result);
    void onCalibrationFailed(const QString &errorMessage);
    void onCalibrationProgress(int current, int total);
    void onVideoFrameTimeout();
    void onVideoCalibrationPoll();

private:
    void setupUI();
    void setupConnections();
    void createPages();
    void createCalibrationPage();
    void displayCurrentImage();
    void updateImageNavigationState();
    void updateProcessedPreview(const cv::Mat &frame);
    bool startVideoPlayback(const QString &videoPath, QString &errorMessage);
    void stopVideoPlayback();

    class Impl;
    QScopedPointer<Impl> d;
};

} // namespace Calibra

#endif // MAINWIDGET_H
