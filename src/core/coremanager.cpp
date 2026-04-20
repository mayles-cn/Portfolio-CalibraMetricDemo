#include "coremanager.h"
#include "calibrationengine.h"
#include "imagemanager.h"

#include <QDebug>
#include <QSettings>
#include <QCoreApplication>
#include <QDir>
#include <QTemporaryDir>

namespace Calibra {

class CoreManager::Impl
{
public:
    Impl() : settings(nullptr), isInitialized(false), 
             calibrationEngine(nullptr), imageManager(nullptr),
             version("1.0.0") {}

    std::unique_ptr<QSettings> settings;
    bool isInitialized;
    QString version;
    
    CalibrationEngine *calibrationEngine;
    ImageManager *imageManager;
    CalibrationResult lastResult;
    
    // 默认网格参数（按内置手绘网格线资源）
    static constexpr int DEFAULT_CORNERS_X = 8;
    static constexpr int DEFAULT_CORNERS_Y = 6;
    static constexpr double DEFAULT_SQUARE_SIZE = 20.0;
};

CoreManager::CoreManager(QObject *parent)
    : QObject(parent)
    , d(new Impl())
{
}

CoreManager::~CoreManager() = default;

CoreManager* CoreManager::instance()
{
    static CoreManager instance;
    return &instance;
}

bool CoreManager::initialize()
{
    if (d->isInitialized) {
        qWarning() << "CoreManager already initialized";
        return true;
    }

    qDebug() << "Initializing CoreManager...";

    // 初始化设置
    d->settings = std::make_unique<QSettings>(
        QCoreApplication::organizationName(),
        QCoreApplication::applicationName()
    );

    // 创建标定引擎
    d->calibrationEngine = new CalibrationEngine(this);
    d->calibrationEngine->setChessboardSize(Impl::DEFAULT_CORNERS_X, Impl::DEFAULT_CORNERS_Y);
    d->calibrationEngine->setSquareSize(Impl::DEFAULT_SQUARE_SIZE);
    
    // 连接标定引擎信号
    connect(d->calibrationEngine, &CalibrationEngine::calibrationCompleted,
            this, &CoreManager::onCalibrationCompleted);
    connect(d->calibrationEngine, &CalibrationEngine::errorOccurred,
            this, &CoreManager::onCalibrationError);
    connect(d->calibrationEngine, &CalibrationEngine::calibrationProgress,
            this, &CoreManager::calibrationProgress);

    // 创建图像管理器
    d->imageManager = new ImageManager(this);

    d->isInitialized = true;
    emit initialized();
    
    qDebug() << "CoreManager initialized successfully";
    qDebug() << "Default chessboard size:" << Impl::DEFAULT_CORNERS_X << "x" << Impl::DEFAULT_CORNERS_Y;
    qDebug() << "Default square size:" << Impl::DEFAULT_SQUARE_SIZE << "mm";
    return true;
}

void CoreManager::shutdown()
{
    if (!d->isInitialized) {
        return;
    }

    qDebug() << "Shutting down CoreManager...";

    d->settings.reset();
    d->isInitialized = false;

    emit shutdownCompleted();
    
    qDebug() << "CoreManager shutdown completed";
}

QString CoreManager::version() const
{
    return d->version;
}

QVariant CoreManager::getConfig(const QString &key, const QVariant &defaultValue) const
{
    if (!d->isInitialized || !d->settings) {
        return defaultValue;
    }
    return d->settings->value(key, defaultValue);
}

void CoreManager::setConfig(const QString &key, const QVariant &value)
{
    if (!d->isInitialized || !d->settings) {
        emit errorOccurred("CoreManager not initialized");
        return;
    }

    d->settings->setValue(key, value);
    emit configChanged(key, value);
}

void CoreManager::clearConfig()
{
    if (!d->isInitialized || !d->settings) {
        return;
    }

    d->settings->clear();
}

CalibrationEngine* CoreManager::calibrationEngine() const
{
    return d->calibrationEngine;
}

ImageManager* CoreManager::imageManager() const
{
    return d->imageManager;
}

void CoreManager::runCalibrationWithBuiltInImages()
{
    if (!d->isInitialized) {
        emit calibrationFailed(QStringLiteral("CoreManager not initialized"));
        return;
    }

    emit calibrationStarted();
    
    // 获取内置的标定图像列表
    QStringList imagePaths = d->imageManager->getCalibrationImageList();
    
    if (imagePaths.isEmpty()) {
        emit calibrationFailed(QStringLiteral("No calibration images found in resources"));
        return;
    }
    
    qDebug() << "Starting calibration with" << imagePaths.size() << "built-in images";
    
    // 执行标定
    CalibrationResult result = d->calibrationEngine->calibrateFromImages(imagePaths);
    
    if (!result.success) {
        emit calibrationFailed(result.errorMessage);
    }
    // 成功信号由 onCalibrationCompleted 槽函数处理
}

void CoreManager::runCalibrationWithVideo(const QString &videoPath)
{
    if (!d->isInitialized) {
        emit calibrationFailed(QStringLiteral("CoreManager not initialized"));
        return;
    }

    emit calibrationStarted();
    
    QString path = videoPath.isEmpty() ? d->imageManager->getCalibrationVideoPath() : videoPath;
    
    qDebug() << "Starting calibration with video:" << path;
    
    // 执行视频标定（默认逐帧处理）
    CalibrationResult result = d->calibrationEngine->calibrateFromVideo(path);
    
    if (!result.success) {
        emit calibrationFailed(result.errorMessage);
    }
    // 成功信号由 onCalibrationCompleted 槽函数处理
}

CalibrationResult CoreManager::lastCalibrationResult() const
{
    return d->lastResult;
}

bool CoreManager::hasCalibrationData() const
{
    return d->lastResult.success;
}

bool CoreManager::saveCalibration(const QString &filePath)
{
    if (!d->lastResult.success) {
        emit errorOccurred(QStringLiteral("No calibration data to save"));
        return false;
    }
    
    return d->calibrationEngine->saveCalibrationResult(filePath, d->lastResult);
}

bool CoreManager::loadCalibration(const QString &filePath)
{
    CalibrationResult result = d->calibrationEngine->loadCalibrationResult(filePath);
    if (result.success) {
        d->lastResult = result;
        emit calibrationCompleted(result);
        return true;
    }
    return false;
}

void CoreManager::onCalibrationCompleted(const CalibrationResult &result)
{
    d->lastResult = result;
    emit calibrationCompleted(result);
}

void CoreManager::onCalibrationError(const QString &errorMessage)
{
    emit calibrationFailed(errorMessage);
}

} // namespace Calibra
