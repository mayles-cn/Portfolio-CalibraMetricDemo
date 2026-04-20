#ifndef PREVIEWWIDGET_H
#define PREVIEWWIDGET_H

#include <QWidget>
#include <QImage>
#include <QScopedPointer>

QT_BEGIN_NAMESPACE
class QLabel;
class QVBoxLayout;
class QHBoxLayout;
class QPushButton;
class QScrollArea;
QT_END_NAMESPACE

namespace Calibra {

/**
 * @brief 预览部件类
 * 用于显示图像/视频预览
 */
class PreviewWidget : public QWidget
{
    Q_OBJECT

public:
    explicit PreviewWidget(QWidget *parent = nullptr);
    ~PreviewWidget();

    // 设置预览图像
    void setImage(const QImage &image);
    void setImage(const QString &filePath);
    
    // 清除预览
    void clear();
    
    // 获取当前图像
    QImage currentImage() const;
    
    // 设置缩放比例
    void setScale(double scale);
    double currentScale() const;
    
    // 适应窗口大小
    void fitToWindow();
    
    // 原始大小
    void originalSize();

signals:
    void imageClicked(const QPoint &pos);
    void scaleChanged(double scale);

protected:
    void wheelEvent(QWheelEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;

private slots:
    void onZoomIn();
    void onZoomOut();
    void onFitToWindow();
    void onOriginalSize();

private:
    void setupUI();
    void updateImageDisplay();

    class Impl;
    QScopedPointer<Impl> d;
};

} // namespace Calibra

#endif // PREVIEWWIDGET_H
