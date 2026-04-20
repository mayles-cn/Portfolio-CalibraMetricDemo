#include "mainwidget.h"
#include "previewwidget.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QStackedWidget>
#include <QCloseEvent>
#include <QDebug>
#include <QFileDialog>
#include <QToolBar>
#include <QAction>
#include <QMessageBox>
#include <QProgressDialog>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QMimeData>
#include <QSplitter>
#include <QFileInfo>
#include <QFile>
#include <QTemporaryFile>
#include <QDir>
#include <QVector>
#include <QTimer>
#include <QIcon>
#include <QShortcut>

#include "coremanager.h"
#include "imagemanager.h"
#include "calibrationengine.h"

#include <opencv2/imgproc.hpp>
#include <opencv2/imgcodecs.hpp>
#include <opencv2/videoio.hpp>
#include <memory>
#include <algorithm>
#include <future>
#include <chrono>

namespace Calibra {
namespace {

QString normalizeResourcePath(const QString &path)
{
    if (path.startsWith(QStringLiteral("qrc:/"))) {
        return QStringLiteral(":/") + path.mid(5);
    }
    return path;
}

bool loadImageFrame(const QString &imagePath, cv::Mat &frame)
{
    frame.release();
    const QString resolvedPath = normalizeResourcePath(imagePath);
    if (resolvedPath.startsWith(QStringLiteral(":/"))) {
        const QImage qImg(resolvedPath);
        if (qImg.isNull()) {
            return false;
        }
        frame = ImageManager::qImageToCvMat(qImg).clone();
        return !frame.empty();
    }

    frame = cv::imread(resolvedPath.toStdString(), cv::IMREAD_COLOR);
    if (!frame.empty()) {
        return true;
    }

    const QImage fallback(resolvedPath);
    if (fallback.isNull()) {
        return false;
    }
    frame = ImageManager::qImageToCvMat(fallback).clone();
    return !frame.empty();
}

bool openVideoForPlayback(const QString &videoPath,
                          cv::VideoCapture &capture,
                          std::unique_ptr<QTemporaryFile> &tempVideoFile,
                          QString &errorMessage)
{
    capture.release();
    tempVideoFile.reset();

    const QString resolvedPath = normalizeResourcePath(videoPath);
    QString openPath = resolvedPath;

    if (resolvedPath.startsWith(QStringLiteral(":/"))) {
        QFile resourceFile(resolvedPath);
        if (!resourceFile.open(QIODevice::ReadOnly)) {
            errorMessage = QStringLiteral("无法打开内置视频资源: %1").arg(videoPath);
            return false;
        }

        tempVideoFile = std::make_unique<QTemporaryFile>(
            QDir::tempPath() + QStringLiteral("/CalibraVideoPreview_XXXXXX.mp4")
        );
        tempVideoFile->setAutoRemove(true);
        if (!tempVideoFile->open()) {
            errorMessage = QStringLiteral("无法创建临时视频文件");
            return false;
        }

        const QByteArray videoBytes = resourceFile.readAll();
        if (videoBytes.isEmpty()) {
            errorMessage = QStringLiteral("内置视频资源为空: %1").arg(videoPath);
            return false;
        }

        if (tempVideoFile->write(videoBytes) != videoBytes.size()) {
            errorMessage = QStringLiteral("写入临时视频文件失败");
            return false;
        }
        tempVideoFile->flush();
        openPath = tempVideoFile->fileName();
    } else if (!QFile::exists(resolvedPath)) {
        errorMessage = QStringLiteral("视频文件不存在: %1").arg(videoPath);
        return false;
    }

    capture.open(openPath.toStdString());
    if (!capture.isOpened()) {
        errorMessage = QStringLiteral("无法打开视频: %1").arg(videoPath);
        return false;
    }
    return true;
}

cv::Point toIntPoint(const cv::Point2f &pt)
{
    return cv::Point(cvRound(pt.x), cvRound(pt.y));
}

void drawChessboardPattern(cv::Mat &image, const std::vector<cv::Point2f> &corners, const QSize &pattern)
{
    if (image.empty() || corners.empty()) {
        return;
    }

    const int minDim = std::min(image.cols, image.rows);
    const int pointRadius = std::max(3, minDim / 260);

    const int cols = pattern.width();
    const int rows = pattern.height();
    if (cols > 1 && rows > 1 && static_cast<int>(corners.size()) >= cols * rows) {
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

    for (const cv::Point2f &pt : corners) {
        cv::circle(image, pt, pointRadius + 1, cv::Scalar(0, 90, 255), cv::FILLED, cv::LINE_AA);
        cv::circle(image, pt, pointRadius - 1, cv::Scalar(250, 250, 250), cv::FILLED, cv::LINE_AA);
    }
    cv::circle(image, corners.front(), pointRadius + 3, cv::Scalar(0, 255, 120), cv::FILLED, cv::LINE_AA);
    cv::circle(image, corners.back(), pointRadius + 3, cv::Scalar(255, 120, 0), cv::FILLED, cv::LINE_AA);
}

} // namespace

class MainWidget::Impl
{
public:
    Impl()
        : mainLayout(nullptr)
        , contentStack(nullptr)
        , statusLabel(nullptr)
        , isInitialized(false)
        , originalPreviewWidget(nullptr)
        , calibratedPreviewWidget(nullptr)
        , actPrevImage(nullptr)
        , actNextImage(nullptr)
        , currentImageIndex(-1)
        , hasCalibrationResult(false)
        , videoTimer(nullptr)
        , calibrationPollTimer(nullptr)
        , isVideoMode(false)
        , progressDialog(nullptr)
        , videoCalibrationRunning(false)
    {}

    QVBoxLayout *mainLayout;
    QStackedWidget *contentStack;
    QLabel *statusLabel;
    bool isInitialized;
    QString currentStatusMessage;

    // 双预览区域
    PreviewWidget *originalPreviewWidget;
    PreviewWidget *calibratedPreviewWidget;
    QAction *actPrevImage;
    QAction *actNextImage;

    // 当前数据
    QStringList currentImagePaths;
    QString currentVideoPath;
    int currentImageIndex;
    cv::Mat currentOriginalFrame;
    CalibrationResult calibrationResult;
    bool hasCalibrationResult;
    cv::VideoCapture previewCapture;
    std::unique_ptr<QTemporaryFile> previewTempVideoFile;
    QTimer *videoTimer;
    QTimer *calibrationPollTimer;
    bool isVideoMode;

    // 进度对话框
    QProgressDialog *progressDialog;

    // 视频标定后台任务
    bool videoCalibrationRunning;
    std::future<CalibrationResult> videoCalibrationFuture;
};

MainWidget::MainWidget(QWidget *parent)
    : QWidget(parent)
    , d(new Impl())
{
    setWindowTitle(tr("Calibra Metric Demo"));
    setMinimumSize(800, 600);

    const QIcon windowIcon(QStringLiteral(":/images/main.png"));
    if (!windowIcon.isNull()) {
        setWindowIcon(windowIcon);
    }
}

MainWidget::~MainWidget()
{
    stopVideoPlayback();
    if (d->videoCalibrationFuture.valid()) {
        d->videoCalibrationFuture.wait();
    }
}

bool MainWidget::initialize()
{
    if (d->isInitialized) {
        qWarning() << "MainWidget already initialized";
        return true;
    }

    qDebug() << "Initializing MainWidget...";

    setupUI();
    setupConnections();
    createPages();

    d->isInitialized = true;
    showStatusMessage(tr("欢迎使用 Calibra Metric Demo v%1").arg(CoreManager::instance()->version()));

    qDebug() << "MainWidget initialized successfully";
    return true;
}

void MainWidget::showStatusMessage(const QString &message, int timeout)
{
    d->currentStatusMessage = message;
    if (d->statusLabel) {
        d->statusLabel->setText(message);
    }

    qDebug() << "Status:" << message;
    Q_UNUSED(timeout)
}

void MainWidget::closeEvent(QCloseEvent *event)
{
    emit closeRequested();
    event->accept();
}

void MainWidget::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    if (d->originalPreviewWidget) {
        d->originalPreviewWidget->fitToWindow();
    }
    if (d->calibratedPreviewWidget) {
        d->calibratedPreviewWidget->fitToWindow();
    }
}

void MainWidget::openImage()
{
    const QStringList filePaths = QFileDialog::getOpenFileNames(
        this,
        tr("打开图片"),
        QString(),
        tr("图像文件 (*.png *.jpg *.jpeg *.bmp *.tiff);;所有文件 (*.*)")
    );

    if (filePaths.isEmpty()) {
        return;
    }

    stopVideoPlayback();
    d->isVideoMode = false;
    d->currentImagePaths = filePaths;
    d->currentVideoPath.clear();
    d->currentImageIndex = 0;

    displayCurrentImage();
    updateImageNavigationState();

    showStatusMessage(tr("已加载 %1 张图片").arg(filePaths.size()));
}

void MainWidget::openVideo()
{
    const QString filePath = QFileDialog::getOpenFileName(
        this,
        tr("打开视频"),
        QString(),
        tr("视频文件 (*.mp4 *.avi *.mkv *.mov);;所有文件 (*.*)")
    );

    if (filePath.isEmpty()) {
        return;
    }

    QString errorMessage;
    if (!startVideoPlayback(filePath, errorMessage)) {
        showStatusMessage(errorMessage);
        QMessageBox::warning(this, tr("视频读取失败"), errorMessage);
        return;
    }

    showStatusMessage(tr("已加载并播放视频: %1").arg(filePath));
}

void MainWidget::calibrateWithBuiltInImages()
{
    if (d->videoCalibrationRunning) {
        showStatusMessage(tr("视频标定正在进行中，请稍候..."));
        return;
    }

    const QStringList builtInPaths = CoreManager::instance()->imageManager()->getCalibrationImageList();
    if (builtInPaths.isEmpty()) {
        showStatusMessage(tr("内置图片不存在，无法标定"));
        QMessageBox::warning(this, tr("内置图片缺失"), tr("未找到内置标定图片资源"));
        return;
    }

    stopVideoPlayback();
    d->isVideoMode = false;
    d->currentImagePaths = builtInPaths;
    d->currentVideoPath.clear();
    d->currentImageIndex = 0;
    displayCurrentImage();
    updateImageNavigationState();

    showStatusMessage(tr("开始使用内置图片进行标定..."));
    d->hasCalibrationResult = false;
    if (d->calibratedPreviewWidget) {
        d->calibratedPreviewWidget->clear();
    }

    if (d->progressDialog) {
        d->progressDialog->close();
        delete d->progressDialog;
        d->progressDialog = nullptr;
    }

    d->progressDialog = new QProgressDialog(tr("正在标定..."), tr("取消"), 0, 100, this);
    d->progressDialog->setWindowModality(Qt::WindowModal);
    d->progressDialog->setValue(0);
    d->progressDialog->show();

    CoreManager::instance()->runCalibrationWithBuiltInImages();
}

void MainWidget::calibrateWithVideo()
{
    if (d->videoCalibrationRunning) {
        showStatusMessage(tr("视频标定正在进行中，请稍候..."));
        return;
    }

    QString videoPath = d->currentVideoPath;
    if (videoPath.isEmpty()) {
        videoPath = CoreManager::instance()->imageManager()->getCalibrationVideoPath();
    }

    QString errorMessage;
    if (!startVideoPlayback(videoPath, errorMessage)) {
        showStatusMessage(errorMessage);
        QMessageBox::warning(this, tr("视频读取失败"), errorMessage);
        return;
    }

    d->hasCalibrationResult = false;
    if (d->calibratedPreviewWidget) {
        d->calibratedPreviewWidget->clear();
    }
    if (d->progressDialog) {
        d->progressDialog->close();
        delete d->progressDialog;
        d->progressDialog = nullptr;
    }
    showStatusMessage(tr("开始视频标定：逐帧处理并实时预览..."));

    CalibrationEngine *engine = CoreManager::instance()->calibrationEngine();
    const QSize chessboard = engine ? engine->chessboardSize() : QSize(8, 6);
    const double squareSize = (engine && engine->squareSize() > 0.0) ? engine->squareSize() : 20.0;
    const int cornersX = std::max(2, chessboard.width());
    const int cornersY = std::max(2, chessboard.height());

    d->videoCalibrationRunning = true;
    d->videoCalibrationFuture = std::async(std::launch::async, [videoPath, cornersX, cornersY, squareSize]() {
        CalibrationEngine workerEngine;
        workerEngine.setChessboardSize(cornersX, cornersY);
        workerEngine.setSquareSize(squareSize);
        return workerEngine.calibrateFromVideo(videoPath, 1);
    });
    if (d->calibrationPollTimer) {
        d->calibrationPollTimer->start(30);
    }
}

void MainWidget::onCalibrationCompleted(const CalibrationResult &result)
{
    d->videoCalibrationRunning = false;
    if (d->calibrationPollTimer && d->calibrationPollTimer->isActive()) {
        d->calibrationPollTimer->stop();
    }

    if (d->progressDialog) {
        d->progressDialog->close();
        delete d->progressDialog;
        d->progressDialog = nullptr;
    }

    d->calibrationResult = result;
    d->hasCalibrationResult = result.success;
    updateProcessedPreview(d->currentOriginalFrame);

    const QString msg = tr("标定完成! RMS: %1, 焦距: (%2, %3)")
                            .arg(result.rms, 0, 'f', 4)
                            .arg(result.focalLengthX(), 0, 'f', 2)
                            .arg(result.focalLengthY(), 0, 'f', 2);
    showStatusMessage(msg);

    QMessageBox::information(
        this,
        tr("标定完成"),
        tr("相机标定已成功完成!\n\nRMS 误差: %1\n焦距: (%2, %3)\n主点: (%4, %5)")
            .arg(result.rms, 0, 'f', 6)
            .arg(result.focalLengthX(), 0, 'f', 2)
            .arg(result.focalLengthY(), 0, 'f', 2)
            .arg(result.principalPointX(), 0, 'f', 2)
            .arg(result.principalPointY(), 0, 'f', 2)
    );
}

void MainWidget::onCalibrationFailed(const QString &errorMessage)
{
    d->videoCalibrationRunning = false;
    if (d->calibrationPollTimer && d->calibrationPollTimer->isActive()) {
        d->calibrationPollTimer->stop();
    }

    if (d->progressDialog) {
        d->progressDialog->close();
        delete d->progressDialog;
        d->progressDialog = nullptr;
    }

    showStatusMessage(tr("标定失败: %1").arg(errorMessage));
    d->hasCalibrationResult = false;
    if (d->calibratedPreviewWidget) {
        d->calibratedPreviewWidget->clear();
    }
    QMessageBox::warning(this, tr("标定失败"), errorMessage);
}

void MainWidget::onCalibrationProgress(int current, int total)
{
    if (!d->progressDialog) {
        return;
    }

    d->progressDialog->setMaximum(total > 0 ? total : 100);
    d->progressDialog->setValue(current);
}

void MainWidget::onVideoCalibrationPoll()
{
    if (!d->videoCalibrationRunning || !d->videoCalibrationFuture.valid()) {
        return;
    }

    const auto status = d->videoCalibrationFuture.wait_for(std::chrono::milliseconds(0));
    if (status != std::future_status::ready) {
        return;
    }

    CalibrationResult result = d->videoCalibrationFuture.get();
    if (result.success) {
        onCalibrationCompleted(result);
        return;
    }

    const QString err = result.errorMessage.isEmpty()
        ? tr("视频标定失败")
        : result.errorMessage;
    onCalibrationFailed(err);
}

void MainWidget::onVideoFrameTimeout()
{
    if (!d->previewCapture.isOpened()) {
        return;
    }

    cv::Mat originalFrame;
    if (!d->previewCapture.read(originalFrame) || originalFrame.empty()) {
        d->previewCapture.set(cv::CAP_PROP_POS_FRAMES, 0);
        if (!d->previewCapture.read(originalFrame) || originalFrame.empty()) {
            stopVideoPlayback();
            showStatusMessage(tr("视频播放结束或读取失败"));
            return;
        }
    }

    d->currentOriginalFrame = originalFrame.clone();
    if (d->originalPreviewWidget) {
        d->originalPreviewWidget->setImage(ImageManager::cvMatToQImage(originalFrame));
    }
    updateProcessedPreview(originalFrame);
}

void MainWidget::showPreviousImage()
{
    if (d->currentImagePaths.isEmpty() || d->currentImageIndex <= 0) {
        return;
    }

    d->currentImageIndex--;
    displayCurrentImage();
    updateImageNavigationState();
}

void MainWidget::showNextImage()
{
    if (d->currentImagePaths.isEmpty() || d->currentImageIndex >= d->currentImagePaths.size() - 1) {
        return;
    }

    d->currentImageIndex++;
    displayCurrentImage();
    updateImageNavigationState();
}

void MainWidget::dragEnterEvent(QDragEnterEvent *event)
{
    if (event->mimeData()->hasUrls()) {
        event->acceptProposedAction();
    }
}

void MainWidget::dropEvent(QDropEvent *event)
{
    const QMimeData *mimeData = event->mimeData();
    if (!mimeData->hasUrls()) {
        return;
    }

    QStringList imagePaths;
    QString videoPath;

    for (const QUrl &url : mimeData->urls()) {
        const QString filePath = url.toLocalFile();
        const QString suffix = QFileInfo(filePath).suffix().toLower();

        if (QStringList({QStringLiteral("png"), QStringLiteral("jpg"), QStringLiteral("jpeg"),
                         QStringLiteral("bmp"), QStringLiteral("tiff")}).contains(suffix)) {
            imagePaths.append(filePath);
        } else if (QStringList({QStringLiteral("mp4"), QStringLiteral("avi"),
                                QStringLiteral("mkv"), QStringLiteral("mov")}).contains(suffix)) {
            videoPath = filePath;
        }
    }

    if (!imagePaths.isEmpty()) {
        stopVideoPlayback();
        d->isVideoMode = false;
        d->currentImagePaths = imagePaths;
        d->currentVideoPath.clear();
        d->currentImageIndex = 0;
        displayCurrentImage();
        updateImageNavigationState();

        showStatusMessage(tr("已拖入 %1 张图片").arg(imagePaths.size()));
    } else if (!videoPath.isEmpty()) {
        QString errorMessage;
        if (!startVideoPlayback(videoPath, errorMessage)) {
            showStatusMessage(errorMessage);
            QMessageBox::warning(this, tr("视频读取失败"), errorMessage);
            return;
        }
        showStatusMessage(tr("已拖入并播放视频: %1").arg(videoPath));
    }

    event->acceptProposedAction();
}

void MainWidget::setupUI()
{
    d->mainLayout = new QVBoxLayout(this);
    d->mainLayout->setSpacing(0);
    d->mainLayout->setContentsMargins(0, 0, 0, 0);

    QWidget *contentWidget = new QWidget(this);
    QHBoxLayout *contentLayout = new QHBoxLayout(contentWidget);
    contentLayout->setSpacing(0);
    contentLayout->setContentsMargins(0, 0, 0, 0);

    d->contentStack = new QStackedWidget(contentWidget);
    contentLayout->addWidget(d->contentStack);

    d->mainLayout->addWidget(contentWidget, 1);
    d->statusLabel = nullptr;
    d->videoTimer = new QTimer(this);
    d->videoTimer->setTimerType(Qt::PreciseTimer);
    d->calibrationPollTimer = new QTimer(this);
    d->calibrationPollTimer->setInterval(30);

    setAcceptDrops(true);
}

void MainWidget::setupConnections()
{
    CoreManager *core = CoreManager::instance();
    connect(core, &CoreManager::calibrationCompleted, this, &MainWidget::onCalibrationCompleted);
    connect(core, &CoreManager::calibrationFailed, this, &MainWidget::onCalibrationFailed);
    connect(core, &CoreManager::calibrationProgress, this, &MainWidget::onCalibrationProgress);
    connect(d->videoTimer, &QTimer::timeout, this, &MainWidget::onVideoFrameTimeout);
    connect(d->calibrationPollTimer, &QTimer::timeout, this, &MainWidget::onVideoCalibrationPoll);
}

void MainWidget::createPages()
{
    createCalibrationPage();
}

void MainWidget::createCalibrationPage()
{
    QWidget *calibrationPage = new QWidget();
    QVBoxLayout *pageLayout = new QVBoxLayout(calibrationPage);
    pageLayout->setSpacing(0);
    pageLayout->setContentsMargins(0, 0, 0, 0);

    QToolBar *toolBar = new QToolBar(this);
    QAction *actOpenImage = toolBar->addAction(tr("打开图片"));
    QAction *actOpenVideo = toolBar->addAction(tr("打开视频"));
    toolBar->addSeparator();
    d->actPrevImage = toolBar->addAction(tr("上一张"));
    d->actNextImage = toolBar->addAction(tr("下一张"));
    toolBar->addSeparator();
    QAction *actCalibrateImages = toolBar->addAction(tr("使用内置图片标定"));
    QAction *actCalibrateVideo = toolBar->addAction(tr("使用视频标定"));

    connect(actOpenImage, &QAction::triggered, this, &MainWidget::openImage);
    connect(actOpenVideo, &QAction::triggered, this, &MainWidget::openVideo);
    connect(d->actPrevImage, &QAction::triggered, this, &MainWidget::showPreviousImage);
    connect(d->actNextImage, &QAction::triggered, this, &MainWidget::showNextImage);
    connect(actCalibrateImages, &QAction::triggered, this, &MainWidget::calibrateWithBuiltInImages);
    connect(actCalibrateVideo, &QAction::triggered, this, &MainWidget::calibrateWithVideo);

    QShortcut *shortcutPrev = new QShortcut(QKeySequence(Qt::Key_Left), this);
    QShortcut *shortcutNext = new QShortcut(QKeySequence(Qt::Key_Right), this);
    shortcutPrev->setContext(Qt::WidgetWithChildrenShortcut);
    shortcutNext->setContext(Qt::WidgetWithChildrenShortcut);
    connect(shortcutPrev, &QShortcut::activated, this, &MainWidget::showPreviousImage);
    connect(shortcutNext, &QShortcut::activated, this, &MainWidget::showNextImage);

    pageLayout->addWidget(toolBar);

    QSplitter *splitter = new QSplitter(Qt::Horizontal, calibrationPage);
    splitter->setChildrenCollapsible(false);

    QWidget *originalPanel = new QWidget(splitter);
    QVBoxLayout *originalLayout = new QVBoxLayout(originalPanel);
    originalLayout->setContentsMargins(4, 4, 4, 4);
    originalLayout->setSpacing(4);
    QLabel *originalLabel = new QLabel(tr("原始"), originalPanel);
    originalLabel->setAlignment(Qt::AlignCenter);
    d->originalPreviewWidget = new PreviewWidget(originalPanel);
    originalLayout->addWidget(originalLabel);
    originalLayout->addWidget(d->originalPreviewWidget, 1);

    QWidget *calibratedPanel = new QWidget(splitter);
    QVBoxLayout *calibratedLayout = new QVBoxLayout(calibratedPanel);
    calibratedLayout->setContentsMargins(4, 4, 4, 4);
    calibratedLayout->setSpacing(4);
    QLabel *calibratedLabel = new QLabel(tr("标定后"), calibratedPanel);
    calibratedLabel->setAlignment(Qt::AlignCenter);
    d->calibratedPreviewWidget = new PreviewWidget(calibratedPanel);
    d->calibratedPreviewWidget->clear();
    calibratedLayout->addWidget(calibratedLabel);
    calibratedLayout->addWidget(d->calibratedPreviewWidget, 1);

    splitter->addWidget(originalPanel);
    splitter->addWidget(calibratedPanel);
    splitter->setSizes(QList<int>() << 1 << 1);

    pageLayout->addWidget(splitter, 1);
    d->contentStack->addWidget(calibrationPage);
    updateImageNavigationState();
}

void MainWidget::displayCurrentImage()
{
    if (d->currentImagePaths.isEmpty()) {
        if (d->originalPreviewWidget) {
            d->originalPreviewWidget->clear();
        }
        if (d->calibratedPreviewWidget) {
            d->calibratedPreviewWidget->clear();
        }
        d->currentOriginalFrame.release();
        return;
    }

    d->currentImageIndex = qBound(0, d->currentImageIndex, d->currentImagePaths.size() - 1);
    const QString imagePath = d->currentImagePaths.at(d->currentImageIndex);

    if (d->originalPreviewWidget) {
        d->originalPreviewWidget->setImage(imagePath);
        d->originalPreviewWidget->fitToWindow();
    }

    if (!loadImageFrame(imagePath, d->currentOriginalFrame)) {
        showStatusMessage(tr("图像加载失败: %1").arg(imagePath));
        if (d->calibratedPreviewWidget) {
            d->calibratedPreviewWidget->clear();
        }
        return;
    }
    updateProcessedPreview(d->currentOriginalFrame);

    showStatusMessage(tr("当前图片 %1/%2: %3")
                          .arg(d->currentImageIndex + 1)
                          .arg(d->currentImagePaths.size())
                          .arg(QFileInfo(imagePath).fileName()));
}

void MainWidget::updateImageNavigationState()
{
    const bool hasImages = !d->currentImagePaths.isEmpty();
    if (d->actPrevImage) {
        d->actPrevImage->setEnabled(hasImages && d->currentImageIndex > 0);
    }
    if (d->actNextImage) {
        d->actNextImage->setEnabled(hasImages && d->currentImageIndex >= 0
                                    && d->currentImageIndex < d->currentImagePaths.size() - 1);
    }
}

void MainWidget::updateProcessedPreview(const cv::Mat &frame)
{
    if (!d->calibratedPreviewWidget) {
        return;
    }

    if (frame.empty()) {
        d->calibratedPreviewWidget->clear();
        return;
    }

    CalibrationEngine *engine = CoreManager::instance()->calibrationEngine();
    if (!engine) {
        d->calibratedPreviewWidget->clear();
        return;
    }

    // 视频模式下无论是否已完成标定，都逐帧执行检测并立即预览处理结果
    CornerDetectionResult cornerResult = engine->detectCorners(frame);
    if (cornerResult.found && !cornerResult.image.empty()) {
        cv::Mat displayImage = frame.clone();
        const QSize pattern = engine->chessboardSize();
        drawChessboardPattern(displayImage, cornerResult.corners, pattern);
        d->calibratedPreviewWidget->setImage(ImageManager::cvMatToQImage(displayImage));
        if (!d->isVideoMode) {
            d->calibratedPreviewWidget->fitToWindow();
        }
        return;
    }

    if (!d->hasCalibrationResult) {
        if (d->isVideoMode) {
            d->calibratedPreviewWidget->setImage(ImageManager::cvMatToQImage(frame));
        } else {
            d->calibratedPreviewWidget->clear();
        }
        return;
    }

    cv::Mat undistorted = engine->undistortImage(frame, d->calibrationResult);
    if (undistorted.empty()) {
        d->calibratedPreviewWidget->clear();
        return;
    }
    d->calibratedPreviewWidget->setImage(ImageManager::cvMatToQImage(undistorted));
    if (!d->isVideoMode) {
        d->calibratedPreviewWidget->fitToWindow();
    }
}

bool MainWidget::startVideoPlayback(const QString &videoPath, QString &errorMessage)
{
    stopVideoPlayback();

    if (!openVideoForPlayback(videoPath, d->previewCapture, d->previewTempVideoFile, errorMessage)) {
        return false;
    }

    d->currentVideoPath = videoPath;
    d->currentImagePaths.clear();
    d->currentImageIndex = -1;
    d->isVideoMode = true;
    updateImageNavigationState();

    // 严格逐帧处理：不做预读，不做预处理
    d->currentOriginalFrame.release();
    if (d->originalPreviewWidget) {
        d->originalPreviewWidget->clear();
    }
    if (d->calibratedPreviewWidget) {
        d->calibratedPreviewWidget->clear();
    }

    double fps = d->previewCapture.get(cv::CAP_PROP_FPS);
    if (!(fps > 0.0 && fps <= 120.0)) {
        fps = 30.0;
    }
    const int intervalMs = std::max(15, static_cast<int>(1000.0 / fps));
    d->videoTimer->setInterval(intervalMs);
    d->videoTimer->start();
    onVideoFrameTimeout();

    showStatusMessage(tr("视频已开始播放（逐帧实时处理）"));
    return true;
}

void MainWidget::stopVideoPlayback()
{
    if (d->videoTimer && d->videoTimer->isActive()) {
        d->videoTimer->stop();
    }

    if (d->previewCapture.isOpened()) {
        d->previewCapture.release();
    }

    d->previewTempVideoFile.reset();
    d->isVideoMode = false;
}

} // namespace Calibra
