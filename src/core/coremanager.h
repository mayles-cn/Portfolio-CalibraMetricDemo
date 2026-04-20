#ifndef COREMANAGER_H
#define COREMANAGER_H

#include <QObject>
#include <QString>
#include <QVariant>
#include <QScopedPointer>

// 前向声明
namespace Calibra {
class CalibrationEngine;
class ImageManager;
struct CalibrationResult;
}

namespace Calibra {

/**
 * @brief 核心管理器类
 * 负责管理应用程序的核心功能和标定流程
 */
class CoreManager : public QObject
{
    Q_OBJECT

public:
    explicit CoreManager(QObject *parent = nullptr);
    ~CoreManager();

    // 获取单例实例
    static CoreManager* instance();

    // 初始化核心模块
    bool initialize();

    // 关闭核心模块
    void shutdown();

    // 获取应用程序版本
    QString version() const;

    // 获取/设置配置项
    QVariant getConfig(const QString &key, const QVariant &defaultValue = QVariant()) const;
    void setConfig(const QString &key, const QVariant &value);
    void clearConfig();

    // ===== 标定相关接口 =====
    
    // 获取标定引擎
    CalibrationEngine* calibrationEngine() const;
    
    // 获取图像管理器
    ImageManager* imageManager() const;
    
    // 快速执行标定（使用内置的7张棋盘格图片）
    void runCalibrationWithBuiltInImages();
    
    // 使用视频执行标定
    void runCalibrationWithVideo(const QString &videoPath = QString());
    
    // 获取最后一次标定结果
    CalibrationResult lastCalibrationResult() const;
    
    // 检查是否已完成标定
    bool hasCalibrationData() const;
    
    // 保存标定结果
    bool saveCalibration(const QString &filePath);
    
    // 加载标定结果
    bool loadCalibration(const QString &filePath);

signals:
    // 核心初始化完成信号
    void initialized();

    // 核心关闭信号
    void shutdownCompleted();

    // 配置变更信号
    void configChanged(const QString &key, const QVariant &value);

    // 标定相关信号
    void calibrationStarted();
    void calibrationProgress(int current, int total);
    void calibrationCompleted(const CalibrationResult &result);
    void calibrationFailed(const QString &errorMessage);

    // 错误信号
    void errorOccurred(const QString &errorMessage);

private slots:
    void onCalibrationCompleted(const CalibrationResult &result);
    void onCalibrationError(const QString &errorMessage);

private:
    class Impl;
    QScopedPointer<Impl> d;
};

} // namespace Calibra

#endif // COREMANAGER_H
