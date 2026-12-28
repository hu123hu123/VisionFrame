#include "CircleFindToolWidget.h"
#include "CircleFindTool.h"
#include "GraphicPropertyPage.h"
#include "Frame2DGraphic.h"
#include "FrameToolPlugin.h"

#include <QLabel>
#include <QVBoxLayout>

CircleFindToolWidget::CircleFindToolWidget(CircleFindTool* tool, QWidget* parent)
    : ToolPanel(tool, parent)
    , m_tool(tool)
{
    auto makePage = [this](const QStringList& filter, const QString& hint, const QString& tabTitle)
    {
        auto* host = new QWidget(this);
        auto* lay = new QVBoxLayout(host);
        lay->setContentsMargins(0, 0, 0, 0);
        lay->setSpacing(6);
        auto* page = new GraphicPropertyPage(host);
        page->setCompactMode(true);
        page->setTypeEnabled(false);
        page->setCreateTypeVisible(false);
        page->setPropertyFilter(filter);
        lay->addWidget(page);
        auto* hintLabel = new QLabel(hint, host);
        hintLabel->setWordWrap(true);
        lay->addWidget(hintLabel);
        lay->addStretch(1);
        if (!tabTitle.isEmpty())
            setParamTabName(tabTitle);
        return page;
    };

    // 设置：边缘极性 / 对比度阈值（边缘阈值）/ 边缘选择
    m_setPage = makePage(QStringList{ "polarity","edgeThreshold","edgeSelect" }, QString::fromUtf8("圆弧卡尺参数在「设置 / 卡尺设置」页调整；图像区始终显示卡尺与拟合圆，可直接拖手柄或空白处拖拽重建。"), QString::fromUtf8("设置"));
    setParamPage(m_setPage->parentWidget());

    // 卡尺设置：卡尺数量与几何（与 VisionPro「卡尺设置」页对应）
    m_caliperPage = makePage(QStringList{ "teeth","innerRadius","outerRadius","startAngle","sweepAngle","originX","originY" }, QString(), QString());
    addToolPage(QString::fromUtf8("卡尺设置"), m_caliperPage->parentWidget());

    // 结果页
    auto* resultPage = new QWidget(this);
    auto* rl = new QVBoxLayout(resultPage);
    rl->setContentsMargins(4, 6, 4, 4);
    m_summary = new QLabel(QString::fromUtf8("尚未执行"), resultPage);
    m_summary->setWordWrap(true);
    rl->addWidget(m_summary);
    rl->addStretch(1);
    setResultPage(resultPage);

    if (m_tool)
    {
        bindGraphics();
        refreshResultPage();

        // 属性页 ↔ 工具图形 ↔ 图像视图 双向同步
        const auto onEdited = [this](GraphicPropertyPage* edited)
        {
            if (m_setPage) m_setPage->refreshValues();
            if (m_caliperPage) m_caliperPage->refreshValues();
            refreshGraphicsView();
        };
        connect(m_setPage, &GraphicPropertyPage::graphicEdited, this, [onEdited, this]() { onEdited(m_setPage); });
        connect(m_caliperPage, &GraphicPropertyPage::graphicEdited, this, [onEdited, this]() { onEdited(m_caliperPage); });
        for (GraphicPropertyPage* pg : { m_setPage, m_caliperPage })
        {
            connect(pg, &GraphicPropertyPage::createModeChanged, this, [this](int mode) {
                setGraphicCreateMode(mode);
                if (m_setPage) m_setPage->setCreateMode(mode);
                if (m_caliperPage) m_caliperPage->setCreateMode(mode);
            });
        }
        // 在图像区拖手柄/拖拽重建 → 回刷属性页
        connect(this, &ToolPanel::graphicsEdited, this, [this]() {
            if (m_setPage) m_setPage->refreshValues();
            if (m_caliperPage) m_caliperPage->refreshValues();
        });
    }
}

CircleFindToolWidget::~CircleFindToolWidget() = default;

void CircleFindToolWidget::bindGraphics()
{
    if (!m_tool)
        return;
    std::vector<Frame2DGraphicBase*> g2;
    for (int i = 0; i < m_tool->get2DGraphicCount(); ++i)
        if (auto* g = m_tool->get2DGraphicBase(i))
            g2.push_back(g);
    const cv::Mat img = currentImage();
    const int w = img.empty() ? 0 : img.cols;
    const int h = img.empty() ? 0 : img.rows;
    if (m_setPage)
        m_setPage->setGraphics2D(g2, 0, w, h);
    if (m_caliperPage)
        m_caliperPage->setGraphics2D(g2, 0, w, h);
}

void CircleFindToolWidget::onImageShown()
{
    const cv::Mat img = currentImage();
    if (img.empty())
        return;
    if (m_setPage)
        m_setPage->setImageSize(img.cols, img.rows);
    if (m_caliperPage)
        m_caliperPage->setImageSize(img.cols, img.rows);
    bindGraphics();
}

void CircleFindToolWidget::refreshResultPage()
{
    if (!m_tool || !m_summary)
        return;
    m_summary->setText(QString::fromUtf8("圆心: (%1, %2)  半径: %3\n有效边点数: %4").arg(m_tool->lastCenterX(), 0, 'f', 2).arg(m_tool->lastCenterY(), 0, 'f', 2).arg(m_tool->lastRadius(), 0, 'f', 2).arg(m_tool->lastCount()));
}

VF_REGISTER_TOOL_EDITOR("CircleFindTool", CircleFindTool, CircleFindToolWidget);
