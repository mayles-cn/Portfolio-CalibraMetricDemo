#include <QApplication>
#include <QDebug>
#include <QIcon>

#include "mainwidget.h"
#include "coremanager.h"

int main(int argc, char *argv[])
{
    // 设置应用程序属性
    QApplication app(argc, argv);
    
    // 设置应用程序信息
    QCoreApplication::setOrganizationName("Calibra");
    QCoreApplication::setOrganizationDomain("calibra.com");
    QCoreApplication::setApplicationName("CalibraMetricDemo");
    QCoreApplication::setApplicationVersion("1.0.0");

    const QIcon appIcon(QStringLiteral(":/images/main.png"));
    if (!appIcon.isNull()) {
        app.setWindowIcon(appIcon);
    }
    
    // 设置应用程序样式
    app.setStyle("Fusion");
    
    qDebug() << "Starting" << QCoreApplication::applicationName() 
             << "version" << QCoreApplication::applicationVersion();
    
    // 初始化核心模块
    Calibra::CoreManager *coreManager = Calibra::CoreManager::instance();
    if (!coreManager->initialize()) {
        qCritical() << "Failed to initialize core manager!";
        return -1;
    }
    
    // 创建并初始化主窗口
    Calibra::MainWidget mainWidget;
    if (!mainWidget.initialize()) {
        qCritical() << "Failed to initialize main widget!";
        return -1;
    }
    
    // 连接信号
    QObject::connect(&mainWidget, &Calibra::MainWidget::closeRequested, [&]() {
        qDebug() << "Main widget close requested";
    });
    
    // 默认最大化显示
    mainWidget.showMaximized();
    
    qDebug() << "Application started successfully";
    
    // 运行应用程序事件循环
    int result = app.exec();
    
    // 关闭核心模块
    coreManager->shutdown();
    
    qDebug() << "Application exited with code:" << result;
    
    return result;
}
