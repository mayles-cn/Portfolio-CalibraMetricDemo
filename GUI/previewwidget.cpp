#include "previewwidget.h"

#include <QLabel>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QPushButton>
#include <QScrollArea>
#include <QWheelEvent>
#include <QMouseEvent>
#include <QDebug>

namespace Calibra {

class PreviewWidget::Impl
{
public:
    Impl() : imageLabel(nullptr), scrollArea(nullptr), 
             scale(1.0), minScale(0.1), maxScale(5.0) {}

    QLabel *imageLabel;
    QScrollArea *scrollArea;
    QPushButton *btnZoomIn;
    QPushButton *btnZoomOut;
    QPushButton *btnFit;
    QPushButton *btnOriginal;
    
    QImage originalImage;
    QImage displayImage;
    double scale;
    double minScale;
    double maxScale;
};

PreviewWidget::PreviewWidget(QWidget *parent)
    : QWidget(parent)
    , d(new Impl())
{
    setupUI();
}

PreviewWidget::~PreviewWidget() = default;

void PreviewWidget::setupUI()
{
    QVBoxLayout *mainLayout = new QVBoxLayout(this);
    mainLayout->setSpacing(5);
    mainLayout->setContentsMargins(5, 5, 5, 5);

    // 工具栏
    QHBoxLayout *toolbarLayout = new QHBoxLayout();
    toolbarLayout->setSpacing(5);
    
    d->btnZoomIn = new QPushButton(tr("放大"), this);
    d->btnZoomOut = new QPushButton(tr("缩小"), this);
    d->btnFit = new QPushButton(tr("适应窗口"), this);
    d->btnOriginal = new QPushButton(tr("原始大小"), this);
    
    d->btnZoomIn->setToolTip(tr("放大图像 (Ctrl++)"));
    d->btnZoomOut->setToolTip(tr("缩小图像 (Ctrl+-)"));
    d->btnFit->setToolTip(tr("适应窗口大小 (Ctrl+0)"));
    d->btnOriginal->setToolTip(tr("原始大小 (Ctrl+1)"));
    
    toolbarLayout->addWidget(d->btnZoomIn);
    toolbarLayout->addWidget(d->btnZoomOut);
    toolbarLayout->addWidget(d->btnFit);
    toolbarLayout->addWidget(d->btnOriginal);
    toolbarLayout->addStretch();
    
    mainLayout->addLayout(toolbarLayout);

    // 滚动区域
    d->scrollArea = new QScrollArea(this);
    d->scrollArea->setWidgetResizable(true);
    d->scrollArea->setAlignment(Qt::AlignCenter);
    d->scrollArea->setFrameShape(QFrame::NoFrame);
    d->scrollArea->setStyleSheet("QScrollArea { background-color: #2c3e50; }");

    // 图像标签
    d->imageLabel = new QLabel(this);
    d->imageLabel->setAlignment(Qt::AlignCenter);
    d->imageLabel->setStyleSheet("QLabel { background-color: #2c3e50; color: white; }");
    d->imageLabel->setMinimumSize(400, 300);
    d->imageLabel->setText(tr("暂无预览\n请打开图片或视频"));
    
    d->scrollArea->setWidget(d->imageLabel);
    mainLayout->addWidget(d->scrollArea, 1);

    // 连接信号
    connect(d->btnZoomIn, &QPushButton::clicked, this, &PreviewWidget::onZoomIn);
    connect(d->btnZoomOut, &QPushButton::clicked, this, &PreviewWidget::onZoomOut);
    connect(d->btnFit, &QPushButton::clicked, this, &PreviewWidget::onFitToWindow);
    connect(d->btnOriginal, &QPushButton::clicked, this, &PreviewWidget::onOriginalSize);
}

void PreviewWidget::setImage(const QImage &image)
{
    if (image.isNull()) {
        clear();
        return;
    }

    const bool hadImage = !d->originalImage.isNull();
    d->originalImage = image.copy();
    if (!hadImage) {
        d->scale = 1.0;
    }
    updateImageDisplay();
}

void PreviewWidget::setImage(const QString &filePath)
{
    QString resolvedPath = filePath;
    if (resolvedPath.startsWith(QStringLiteral("qrc:/"))) {
        resolvedPath = QStringLiteral(":/") + resolvedPath.mid(5);
    }

    QImage image(resolvedPath);
    if (image.isNull()) {
        d->imageLabel->setText(tr("无法加载图像:\n%1").arg(filePath));
        return;
    }

    setImage(image);
}

void PreviewWidget::clear()
{
    d->originalImage = QImage();
    d->displayImage = QImage();
    d->imageLabel->setText(tr("暂无预览\n请打开图片或视频"));
    d->imageLabel->setPixmap(QPixmap());
    d->scale = 1.0;
}

QImage PreviewWidget::currentImage() const
{
    return d->originalImage;
}

void PreviewWidget::setScale(double scale)
{
    if (d->originalImage.isNull()) return;
    
    d->scale = qBound(d->minScale, scale, d->maxScale);
    updateImageDisplay();
    emit scaleChanged(d->scale);
}

double PreviewWidget::currentScale() const
{
    return d->scale;
}

void PreviewWidget::fitToWindow()
{
    if (d->originalImage.isNull()) return;
    
    QSize viewportSize = d->scrollArea->viewport()->size();
    QSize imageSize = d->originalImage.size();
    
    double scaleX = static_cast<double>(viewportSize.width()) / imageSize.width();
    double scaleY = static_cast<double>(viewportSize.height()) / imageSize.height();
    
    d->scale = qMin(scaleX, scaleY) * 0.95; // 留一点边距
    d->scale = qBound(d->minScale, d->scale, d->maxScale);
    
    updateImageDisplay();
    emit scaleChanged(d->scale);
}

void PreviewWidget::originalSize()
{
    setScale(1.0);
}

void PreviewWidget::updateImageDisplay()
{
    if (d->originalImage.isNull()) return;

    if (qFuzzyCompare(d->scale, 1.0)) {
        d->displayImage = d->originalImage;
    } else {
        d->displayImage = d->originalImage.scaled(
            static_cast<int>(d->originalImage.width() * d->scale),
            static_cast<int>(d->originalImage.height() * d->scale),
            Qt::KeepAspectRatio,
            Qt::SmoothTransformation);
    }

    d->imageLabel->setPixmap(QPixmap::fromImage(d->displayImage));
    d->imageLabel->resize(d->displayImage.size());
}

void PreviewWidget::wheelEvent(QWheelEvent *event)
{
    if (d->originalImage.isNull()) {
        QWidget::wheelEvent(event);
        return;
    }

    double delta = event->angleDelta().y() / 120.0;
    double newScale = d->scale + (delta * 0.1);
    setScale(newScale);
    
    event->accept();
}

void PreviewWidget::mousePressEvent(QMouseEvent *event)
{
    if (d->originalImage.isNull()) {
        QWidget::mousePressEvent(event);
        return;
    }

    // 计算在原始图像中的坐标
    QPoint pos = d->imageLabel->mapFrom(this, event->pos());
    
    if (d->imageLabel->rect().contains(pos)) {
        // 转换为原始图像坐标
        int origX = static_cast<int>(pos.x() / d->scale);
        int origY = static_cast<int>(pos.y() / d->scale);
        emit imageClicked(QPoint(origX, origY));
    }
    
    QWidget::mousePressEvent(event);
}

void PreviewWidget::onZoomIn()
{
    setScale(d->scale * 1.2);
}

void PreviewWidget::onZoomOut()
{
    setScale(d->scale / 1.2);
}

void PreviewWidget::onFitToWindow()
{
    fitToWindow();
}

void PreviewWidget::onOriginalSize()
{
    originalSize();
}

} // namespace Calibra
