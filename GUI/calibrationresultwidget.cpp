#include "calibrationresultwidget.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QLabel>
#include <QTableWidget>
#include <QPushButton>
#include <QGroupBox>
#include <QHeaderView>
#include <QDebug>

namespace Calibra {

class CalibrationResultWidget::Impl
{
public:
    Impl() : resultValid(false) {}

    CalibrationResult result;
    bool resultValid;
    
    // 显示标签
    QLabel *lblRms;
    QLabel *lblFocalX;
    QLabel *lblFocalY;
    QLabel *lblPrincipalX;
    QLabel *lblPrincipalY;
    QLabel *lblImageSize;
    
    // 畸变系数表格
    QTableWidget *distCoeffsTable;
};

CalibrationResultWidget::CalibrationResultWidget(QWidget *parent)
    : QWidget(parent)
    , d(new Impl())
{
    setupUI();
}

CalibrationResultWidget::~CalibrationResultWidget() = default;

void CalibrationResultWidget::setupUI()
{
    QVBoxLayout *mainLayout = new QVBoxLayout(this);
    mainLayout->setSpacing(10);
    mainLayout->setContentsMargins(10, 10, 10, 10);

    // 标题
    QLabel *titleLabel = new QLabel(tr("标定结果"), this);
    titleLabel->setStyleSheet("font-size: 16px; font-weight: bold; color: #2c3e50;");
    mainLayout->addWidget(titleLabel);

    // 基本信息组
    QGroupBox *basicGroup = new QGroupBox(tr("基本信息"), this);
    QGridLayout *basicLayout = new QGridLayout(basicGroup);
    basicLayout->setSpacing(5);

    d->lblRms = new QLabel(tr("重投影误差: --"), this);
    d->lblImageSize = new QLabel(tr("图像尺寸: --"), this);
    
    basicLayout->addWidget(new QLabel(tr("RMS 误差:")), 0, 0);
    basicLayout->addWidget(d->lblRms, 0, 1);
    basicLayout->addWidget(new QLabel(tr("图像尺寸:")), 1, 0);
    basicLayout->addWidget(d->lblImageSize, 1, 1);
    
    mainLayout->addWidget(basicGroup);

    // 相机内参组
    QGroupBox *intrinsicGroup = new QGroupBox(tr("相机内参"), this);
    QGridLayout *intrinsicLayout = new QGridLayout(intrinsicGroup);
    intrinsicLayout->setSpacing(5);

    d->lblFocalX = new QLabel(tr("--"), this);
    d->lblFocalY = new QLabel(tr("--"), this);
    d->lblPrincipalX = new QLabel(tr("--"), this);
    d->lblPrincipalY = new QLabel(tr("--"), this);
    
    intrinsicLayout->addWidget(new QLabel(tr("焦距 X (fx):")), 0, 0);
    intrinsicLayout->addWidget(d->lblFocalX, 0, 1);
    intrinsicLayout->addWidget(new QLabel(tr("焦距 Y (fy):")), 1, 0);
    intrinsicLayout->addWidget(d->lblFocalY, 1, 1);
    intrinsicLayout->addWidget(new QLabel(tr("主点 X (cx):")), 2, 0);
    intrinsicLayout->addWidget(d->lblPrincipalX, 2, 1);
    intrinsicLayout->addWidget(new QLabel(tr("主点 Y (cy):")), 3, 0);
    intrinsicLayout->addWidget(d->lblPrincipalY, 3, 1);
    
    mainLayout->addWidget(intrinsicGroup);

    // 畸变系数组
    QGroupBox *distortionGroup = new QGroupBox(tr("畸变系数"), this);
    QVBoxLayout *distortionLayout = new QVBoxLayout(distortionGroup);
    
    d->distCoeffsTable = new QTableWidget(5, 2, this);
    d->distCoeffsTable->setHorizontalHeaderLabels(QStringList() << tr("系数") << tr("值"));
    d->distCoeffsTable->horizontalHeader()->setStretchLastSection(true);
    d->distCoeffsTable->verticalHeader()->setVisible(false);
    d->distCoeffsTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    d->distCoeffsTable->setMaximumHeight(150);
    
    QStringList coeffNames;
    coeffNames << "k1" << "k2" << "p1" << "p2" << "k3";
    for (int i = 0; i < 5; ++i) {
        d->distCoeffsTable->setItem(i, 0, new QTableWidgetItem(coeffNames[i]));
        d->distCoeffsTable->setItem(i, 1, new QTableWidgetItem("--"));
    }
    
    distortionLayout->addWidget(d->distCoeffsTable);
    mainLayout->addWidget(distortionGroup);
    mainLayout->addStretch();
}

void CalibrationResultWidget::setCalibrationResult(const CalibrationResult &result)
{
    d->result = result;
    d->resultValid = result.success;
    
    updateDisplay();
}

void CalibrationResultWidget::clear()
{
    d->result = CalibrationResult();
    d->resultValid = false;
    
    d->lblRms->setText("--");
    d->lblImageSize->setText("--");
    d->lblFocalX->setText("--");
    d->lblFocalY->setText("--");
    d->lblPrincipalX->setText("--");
    d->lblPrincipalY->setText("--");
    
    for (int i = 0; i < 5; ++i) {
        d->distCoeffsTable->item(i, 1)->setText("--");
    }
}

CalibrationResult CalibrationResultWidget::currentResult() const
{
    return d->result;
}

void CalibrationResultWidget::updateDisplay()
{
    if (!d->resultValid) {
        clear();
        return;
    }

    // 基本信息
    d->lblRms->setText(QString::number(d->result.rms, 'f', 6));
    d->lblImageSize->setText(QString("%1 x %2")
        .arg(d->result.imageSize.width())
        .arg(d->result.imageSize.height()));

    // 相机内参
    d->lblFocalX->setText(QString::number(d->result.focalLengthX(), 'f', 4));
    d->lblFocalY->setText(QString::number(d->result.focalLengthY(), 'f', 4));
    d->lblPrincipalX->setText(QString::number(d->result.principalPointX(), 'f', 4));
    d->lblPrincipalY->setText(QString::number(d->result.principalPointY(), 'f', 4));

    // 畸变系数（只显示前5个）
    int coeffCount = std::min(5, d->result.distCoeffs.rows * d->result.distCoeffs.cols);
    for (int i = 0; i < 5; ++i) {
        if (i < coeffCount) {
            double value = d->result.distCoeffs.at<double>(i);
            d->distCoeffsTable->item(i, 1)->setText(QString::number(value, 'f', 6));
        } else {
            d->distCoeffsTable->item(i, 1)->setText("0.0");
        }
    }
}

} // namespace Calibra
