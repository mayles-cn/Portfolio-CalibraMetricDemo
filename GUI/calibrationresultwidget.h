#ifndef CALIBRATIONRESULTWIDGET_H
#define CALIBRATIONRESULTWIDGET_H

#include <QWidget>
#include <QScopedPointer>

#include "calibrationengine.h"

QT_BEGIN_NAMESPACE
class QLabel;
class QTableWidget;
QT_END_NAMESPACE

namespace Calibra {

/**
 * @brief 标定结果展示部件
 * 用于显示标定结果参数（简洁版）
 */
class CalibrationResultWidget : public QWidget
{
    Q_OBJECT

public:
    explicit CalibrationResultWidget(QWidget *parent = nullptr);
    ~CalibrationResultWidget();

    // 设置标定结果
    void setCalibrationResult(const CalibrationResult &result);
    
    // 清除显示
    void clear();
    
    // 获取当前结果
    CalibrationResult currentResult() const;

private:
    void setupUI();
    void updateDisplay();

    class Impl;
    QScopedPointer<Impl> d;
};

} // namespace Calibra

#endif // CALIBRATIONRESULTWIDGET_H
