#include "page_script_guide.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QTextBrowser>
#include <QVBoxLayout>

namespace {

QString escapeHtml(QString text)
{
    text.replace(QChar(u'&'), QStringLiteral("&amp;"));
    text.replace(QChar(u'<'), QStringLiteral("&lt;"));
    text.replace(QChar(u'>'), QStringLiteral("&gt;"));
    return text;
}

QString codeBlock(const QString& code)
{
    QString body = escapeHtml(code);
    body.replace(QChar(u'\n'), QStringLiteral("<br>"));
    return QStringLiteral(
        "<table width=\"100%\" cellspacing=\"0\" cellpadding=\"8\" bgcolor=\"#eef3ef\">"
        "<tr><td><span style=\"font-family:'Consolas','Courier New',monospace; color:#1d5b4d; font-size:13px;\">"
        "%1</span></td></tr></table>")
        .arg(body);
}

QString sampleBox(const QString& inner)
{
    return QStringLiteral(
        "<table width=\"100%\" cellspacing=\"0\" cellpadding=\"8\" bgcolor=\"#ffffff\" "
        "border=\"1\" bordercolor=\"#dbe4de\"><tr><td>%1</td></tr></table>")
        .arg(inner);
}

QString exampleCard(const QString& title, const QString& code, const QString& effect,
    const QString& note = {})
{
    QString result = QStringLiteral(
        "<h3 style=\"color:#253431; font-size:15px; margin-top:16px; margin-bottom:6px;\">%1</h3>")
        .arg(escapeHtml(title));
    result += codeBlock(code);
    result += QStringLiteral(
        "<p style=\"color:#6e7d74; font-size:12px; margin-top:7px; margin-bottom:3px;\">效果</p>");
    result += sampleBox(effect);
    if (!note.isEmpty()) {
        result += QStringLiteral(
            "<p style=\"color:#506962; font-size:12px; margin-top:4px;\">%1</p>")
            .arg(note);
    }
    return result;
}

QString sectionHeading(const QString& anchor, const QString& title)
{
    return QStringLiteral(
        "<a name=\"%1\"></a>"
        "<h2 style=\"color:#1d5b4d; font-size:19px; margin-top:24px; margin-bottom:8px;\">%2</h2>")
        .arg(anchor, escapeHtml(title));
}

QString threeColumnRow(const QString& left, const QString& middle, const QString& right)
{
    return QStringLiteral(
        "<table width=\"100%\" cellspacing=\"0\" cellpadding=\"0\"><tr>"
        "<td width=\"33%\" align=\"left\">%1</td>"
        "<td width=\"34%\" align=\"center\">%2</td>"
        "<td width=\"33%\" align=\"right\">%3</td>"
        "</tr></table>")
        .arg(left, middle, right);
}

QString guideHtml()
{
    QString html;
    html += QStringLiteral(R"HTML(
<html><head><meta charset="utf-8"></head>
<body style="color:#253431; font-size:13px;">
<h1 style="color:#253431; font-size:24px; margin-bottom:4px;">页眉页脚表达式指南</h1>
<p style="color:#6e7d74; font-size:13px; margin-top:0px;">页眉和页脚共用同一套表达式。这里列出全部函数、变量、写法、示例与效果。</p>

<a name="quick"></a>
<h2 style="color:#1d5b4d; font-size:19px; margin-top:22px; margin-bottom:8px;">快速开始</h2>
<p>页眉和页脚各自保存一段代码：页眉默认留空，页脚默认 <code>{PAGE}</code>。编辑区、PDF、LaTeX 和 DOCX 导出都由同一份代码派生。</p>
<p><b>普通页脚</b>不需要写 <code>f""</code>，直接写模板：</p>
)HTML");
    html += codeBlock(QStringLiteral(R"CODE(第 {PAGE} 页 / 共 {PAGES} 页)CODE"));
    html += QStringLiteral(R"HTML(
<p style="margin-top:8px;"><b>三栏页眉</b>用布局函数，位置由函数决定：</p>
)HTML");
    html += codeBlock(QStringLiteral(R"CODE(left("文档标题") + right(f"第 {PAGE} 页"))CODE"));
    html += sampleBox(threeColumnRow(QStringLiteral("文档标题"), QString(), QStringLiteral("第 1 页")));
    html += QStringLiteral(R"HTML(
<p style="color:#506962; font-size:12px; margin-top:4px;">左栏为「文档标题」，右栏为当前页码，中栏留空。</p>
<h3 style="color:#253431; font-size:15px; margin-top:16px; margin-bottom:6px;">输入辅助</h3>
<table width="100%" cellspacing="0" cellpadding="6" border="1" bordercolor="#dbe4de">
<tr bgcolor="#eef3ef"><td width="22%"><b>功能</b></td><td><b>说明</b></td></tr>
<tr><td><b>前缀补全</b></td><td>输入 <code>l</code> 会列出 <code>left()</code>、<code>line_above()</code>、<code>line_below()</code>，输入 <code>P</code> 会列出 <code>PAGE</code>、<code>PAGES</code> 等变量。按 Tab / Shift+Tab 或方向键切换，Enter 确认，Esc 关闭。</td></tr>
<tr><td><b>函数补全</b></td><td>确认布局或线条函数后自动补上括号，并把光标放到括号内。</td></tr>
<tr><td><b>参数位置提示</b></td><td>光标位于多参数函数的某个参数位置时，以暗色显示该位置的含义与取值范围。</td></tr>
<tr><td><b>颜色参数</b></td><td>在颜色位置列出带颜色格子的候选；点击色块或按 Enter 会把带引号的颜色填入当前位置；「自定义颜色…」会打开取色器。</td></tr>
</table>
)HTML");

    html += sectionHeading(QStringLiteral("syntax"), QStringLiteral("基本语法"));
    html += QStringLiteral(R"HTML(
<p>采用受限的 Python 风格表达式，不内嵌 Python 解释器；不支持循环、赋值、<code>import</code>、任意函数调用或属性访问。</p>
<table width="100%" cellspacing="0" cellpadding="6" border="1" bordercolor="#dbe4de">
<tr bgcolor="#eef3ef"><td width="24%"><b>写法</b></td><td><b>说明 / 例子</b></td></tr>
<tr><td>模板插值</td><td><code>第 {PAGE} 页 / 共 {PAGES} 页</code>；默认输出在中间栏。</td></tr>
<tr><td>字符串 / f-string</td><td><code>"文本"</code>、<code>f"第 {PAGE} 页"</code>；用 <code>+</code> 拼接字符串。</td></tr>
<tr><td>运算</td><td><code>+ - * // %</code>（整数运算，<code>//</code> 为整除）；如 <code>{PAGE + 4}</code>。</td></tr>
<tr><td>比较与逻辑</td><td><code>== != &lt; &lt;= &gt; &gt;=</code>、<code>and / or / not</code>；如 <code>PAGE % 2 == 0</code>。</td></tr>
<tr><td>条件表达式</td><td><code>A if 条件 else B</code>；两个分支类型需要一致。</td></tr>
<tr><td>布尔值</td><td><code>True</code> / <code>False</code>。</td></tr>
<tr><td>格式</td><td><code>{PAGE:02d}</code>、<code>{PAGE:roman}</code>、<code>{PAGE:ROMAN}</code>、<code>{PAGE + 4}</code>。</td></tr>
<tr><td>注释</td><td>不支持注释；代码区可换行，空白不影响结果。</td></tr>
</table>
<p style="color:#506962; font-size:12px; margin-top:6px;">语法错误会显示在代码区下方，并禁用「确定」；修正后自动恢复预览。</p>
)HTML");

    html += sectionHeading(QStringLiteral("functions"), QStringLiteral("全部函数"));
    html += QStringLiteral(R"HTML(
<p>目前共有 5 个函数：3 个布局函数和 2 个线条样式函数。</p>
<h3 style="color:#253431; font-size:15px; margin-top:14px; margin-bottom:6px;">布局函数</h3>
<table width="100%" cellspacing="0" cellpadding="6" border="1" bordercolor="#dbe4de">
<tr bgcolor="#eef3ef"><td width="27%"><b>函数</b></td><td><b>作用与例子</b></td></tr>
<tr><td><code>left(内容)</code></td><td>放在左栏；如 <code>left("文档标题")</code>。<code>left()</code> 表示空左栏。</td></tr>
<tr><td><code>middle(内容)</code></td><td>放在中间栏；默认页脚模板就输出在中间栏。</td></tr>
<tr><td><code>right(内容)</code></td><td>放在右栏；如 <code>right(f"第 {PAGE} 页")</code>。<code>right()</code> 表示空右栏。</td></tr>
</table>
<p style="margin-top:8px;">多个布局可用 <code>+</code> 组合，例如 <code>left("左") + middle("中") + right("右")</code>；布局函数<b>不能互相嵌套</b>，例如 <code>left(right("x"))</code> 会报错。</p>
)HTML");
    html += sampleBox(threeColumnRow(QStringLiteral("左"), QStringLiteral("中"), QStringLiteral("右")));
    html += QStringLiteral(R"HTML(
<h3 style="color:#253431; font-size:15px; margin-top:16px; margin-bottom:6px;">线条样式函数</h3>
<table width="100%" cellspacing="0" cellpadding="6" border="1" bordercolor="#dbe4de">
<tr bgcolor="#eef3ef"><td width="27%"><b>函数</b></td><td><b>作用、参数与例子</b></td></tr>
<tr><td><code>line_above(内容[, 粗细, 颜色])</code></td><td>在整行内容上方画一条横线。粗细单位 pt，范围 0.25～12，默认 0.5；颜色默认 <code>#000000</code>，如 <code>"#7a8a82"</code>。<br>例：<code>line_above(f"第 {PAGE} 页")</code></td></tr>
<tr><td><code>line_below(内容[, 粗细, 颜色])</code></td><td>在整行内容下方画一条横线，参数同上。<br>例：<code>line_below(left("标题") + right(f"第 {PAGE} 页"))</code></td></tr>
</table>
<p style="margin-top:8px;">线条函数只能包在<b>整个表达式最外层</b>；可以上下同时使用（如 <code>line_above(line_below(内容))</code>），但同一侧不能重复。包在样式函数里的内容需要是表达式，有插值时请使用 f-string。</p>
)HTML");
    html += sampleBox(QStringLiteral(
        "<table width=\"100%\" cellspacing=\"0\" cellpadding=\"0\"><tr>"
        "<td align=\"left\">文档标题</td><td align=\"right\">第 1 页</td></tr></table>"
        "<hr color=\"#7a8a82\" size=\"2\">"));
    html += QStringLiteral(R"HTML(
<p style="color:#506962; font-size:12px; margin-top:4px;"><code>line_below(left("文档标题") + right(f"第 {PAGE} 页"))</code> 的效果示意。</p>
)HTML");

    html += sectionHeading(QStringLiteral("variables"), QStringLiteral("全部变量"));
    html += QStringLiteral(R"HTML(
<p style="color:#506962; font-size:12px;">示例取值按文档共 3 页、2 节，当前为第 1 节首页（页码 1）计算。</p>
<table width="100%" cellspacing="0" cellpadding="6" border="1" bordercolor="#dbe4de">
<tr bgcolor="#eef3ef"><td width="24%"><b>变量</b></td><td width="38%"><b>含义</b></td><td><b>示例与取值</b></td></tr>
<tr><td><code>PAGE</code></td><td>当前页逻辑页码数值，受分节起始页码影响。</td><td><code>{PAGE}</code> → 1；<code>{PAGE:roman}</code> → i</td></tr>
<tr><td><code>PAGES</code></td><td>文档总页数。</td><td><code>共 {PAGES} 页</code> → 共 3 页</td></tr>
<tr><td><code>INDEX</code></td><td>物理页下标，从 0 开始，跨分节连续。</td><td><code>{INDEX}</code> → 0</td></tr>
<tr><td><code>SECTION</code></td><td>当前节序号，从 1 开始。</td><td><code>第 {SECTION} 节</code> → 第 1 节</td></tr>
<tr><td><code>SECTION_INDEX</code></td><td>当前节序号，从 0 开始。</td><td><code>{SECTION_INDEX}</code> → 0</td></tr>
<tr><td><code>SECTIONS</code></td><td>文档总节数。</td><td><code>共 {SECTIONS} 节</code> → 共 2 节</td></tr>
<tr><td><code>SECTION_PAGE_INDEX</code></td><td>当前页在本节内的页下标，从 0 开始。</td><td><code>{SECTION_PAGE_INDEX}</code> → 0</td></tr>
<tr><td><code>SECTION_PAGES</code></td><td>当前节总页数。</td><td><code>本节共 {SECTION_PAGES} 页</code> → 本节共 2 页</td></tr>
</table>
<p style="color:#506962; font-size:12px; margin-top:6px;">说明：<code>PAGE</code> 是数值，显示格式由格式写法（如 <code>{PAGE:roman}</code>）决定；从 Word 导入时若某节使用罗马页码格式，导入结果会写成对应的显式格式。</p>
)HTML");

    html += sectionHeading(QStringLiteral("examples"), QStringLiteral("常用示例"));
    html += exampleCard(QStringLiteral("页眉下划线"),
        QStringLiteral(R"CODE(line_below(left("文档标题") + right(f"第 {PAGE} 页")))CODE"),
        QStringLiteral(
            "<table width=\"100%\" cellspacing=\"0\" cellpadding=\"0\"><tr>"
            "<td align=\"left\">文档标题</td><td align=\"right\">第 1 页</td></tr></table>"
            "<hr color=\"#7a8a82\" size=\"2\">"),
        QStringLiteral("编辑区、PDF、LaTeX、Word 中都会在页眉文字下方绘制横线。"));
    html += exampleCard(QStringLiteral("页脚上划线（自定义粗细和颜色）"),
        QStringLiteral(R"CODE(line_above(f"第 {PAGE} 页 / 共 {PAGES} 页", 0.75, "#7a8a82"))CODE"),
        QStringLiteral(
            "<hr color=\"#7a8a82\" size=\"2\">"
            "<table width=\"100%\" cellspacing=\"0\" cellpadding=\"0\"><tr>"
            "<td align=\"center\">第 1 页 / 共 3 页</td></tr></table>"),
        QStringLiteral("页脚文字上方一条 0.75 pt 的灰绿色横线。"));
    html += exampleCard(QStringLiteral("奇偶页分居左右"),
        QStringLiteral(R"CODE(left(f"奇 {PAGE}") if PAGE % 2 else right(f"偶 {PAGE}"))CODE"),
        QStringLiteral(
            "<table width=\"100%\" cellspacing=\"0\" cellpadding=\"3\"><tr><td align=\"left\">奇 1</td></tr>"
            "<tr><td align=\"right\">偶 2</td></tr></table>"),
        QStringLiteral("奇数页靠左，偶数页靠右；比 Word 的奇偶页不同更灵活。"));
    html += exampleCard(QStringLiteral("首页封面"),
        QStringLiteral(R"CODE({"封面" if INDEX == 0 else f"第 {PAGE} 页 / 共 {PAGES} 页"})CODE"),
        QStringLiteral(
            "<table width=\"100%\" cellspacing=\"0\" cellpadding=\"3\"><tr><td align=\"center\">封面</td></tr>"
            "<tr><td align=\"center\">第 2 页 / 共 3 页</td></tr></table>"),
        QStringLiteral("首页显示「封面」，后续页面显示页码。"));
    html += exampleCard(QStringLiteral("每节首页特殊"),
        QStringLiteral(R"CODE({"节首 " if SECTION_PAGE_INDEX == 0 else ""}第 {PAGE} 页)CODE"),
        QStringLiteral(
            "<table width=\"100%\" cellspacing=\"0\" cellpadding=\"3\"><tr><td align=\"center\">节首 第 1 页</td></tr>"
            "<tr><td align=\"center\">第 2 页</td></tr></table>"),
        QStringLiteral("每节的第一页带「节首」前缀，其余页面正常显示。"));
    html += exampleCard(QStringLiteral("本节页码与上下双线"),
        QStringLiteral(R"CODE(line_above(line_below(left(f"第 {SECTION} 节") + right(f"{PAGE} / {SECTION_PAGES} 页"))))CODE"),
        QStringLiteral(
            "<hr color=\"#7a8a82\" size=\"1\">"
            "<table width=\"100%\" cellspacing=\"0\" cellpadding=\"0\"><tr>"
            "<td align=\"left\">第 1 节</td><td align=\"right\">1 / 2 页</td></tr></table>"
            "<hr color=\"#7a8a82\" size=\"1\">"),
        QStringLiteral("上下两条线包住一行文字，同时展示本节序号与本节总页数。"));
    html += exampleCard(QStringLiteral("只剩一条线（无文字）"),
        QStringLiteral(R"CODE(line_below())CODE"),
        QStringLiteral("<hr color=\"#7a8a82\" size=\"2\">"),
        QStringLiteral("样式函数可以不带内容，只绘制一条分隔线。"));

    html += sectionHeading(QStringLiteral("limits"), QStringLiteral("多端效果与边界"));
    html += QStringLiteral(R"HTML(
<table width="100%" cellspacing="0" cellpadding="6" border="1" bordercolor="#dbe4de">
<tr bgcolor="#eef3ef"><td width="20%"><b>场景</b></td><td><b>效果</b></td></tr>
<tr><td><b>编辑区 / PDF</b></td><td>逐页计算变量，按 <code>left</code>、<code>middle</code>、<code>right</code> 绘制三栏，并按字体度量绘制上下横线。</td></tr>
<tr><td><b>LaTeX</b></td><td>表达式转换为 TeX 计数器、条件和 <code>\ReadonlyShipoutCounter</code>；总页数、本节总页数通过 <code>.aux</code> 辅助信息在重跑后得到；横线转换为带颜色的 <code>\rule</code>。</td></tr>
<tr><td><b>DOCX</b></td><td><code>PAGE</code>、<code>PAGES</code>、<code>SECTION</code>、<code>SECTIONPAGES</code> 等映射为 Word 原生域；首页、奇偶页条件拆分为 first / even / default 部件；横线写入段落边框 <code>w:pBdr</code> 的 <code>w:top</code> / <code>w:bottom</code>。</td></tr>
<tr><td><b>Word 往返</b></td><td>导出的 DOCX 中保存隐藏表达式代码和语义指纹；未改动时重新打开可恢复原代码，在 Word 中改过页眉或页脚时则按当前 Word 内容重新转换。</td></tr>
</table>
<h3 style="color:#253431; font-size:15px; margin-top:16px; margin-bottom:6px;">边界</h3>
<table width="100%" cellspacing="0" cellpadding="6" border="1" bordercolor="#dbe4de">
<tr bgcolor="#eef3ef"><td width="20%"><b>项目</b></td><td><b>说明</b></td></tr>
<tr><td><b>布局</b></td><td>页眉和页脚各自只支持单行左 / 中 / 右三栏布局。</td></tr>
<tr><td><b>横线样式</b></td><td>目前只支持内容上方或下方的单条实线，可调粗细和颜色；暂不支持虚线、双线、四周边框或整页边框。</td></tr>
<tr><td><b>样式一致性</b></td><td>线条样式在一个页眉或页脚中保持一致；文字内容可以用条件表达式按页变化。Word 中若不同变体或不同节的边框样式不一致，会按复杂原稿保留。</td></tr>
<tr><td><b>Word 原稿</b></td><td>复杂多段落、表格、图片、形状、未知域或第三方插件字段无法转换为表达式时，会保留原稿并提示。</td></tr>
<tr><td><b>Word 动态导出</b></td><td>依赖无法映射条件的表达式会在导出时明确报错；Word 没有「物理页下标」这类原生域，分节重启页码时 <code>INDEX</code> 无法稳定映射为动态 Word 域。</td></tr>
<tr><td><b>Word 导入</b></td><td>页码格式目前支持阿拉伯数字、大小写罗马数字；其他格式暂不支持转换。</td></tr>
<tr><td><b>分页差异</b></td><td>编辑区使用 Qt 分页，Word 和 LaTeX 使用各自排版引擎，分页位置可能有细微差异；Word 打开后由自身域重新计算页码。</td></tr>
</table>
</body></html>
)HTML");
    return html;
}

}

PageScriptGuideDialog::PageScriptGuideDialog(QWidget* parent) : QDialog(parent)
{
    setObjectName(QStringLiteral("pageScriptGuideDialog"));
    setWindowTitle(tr("页眉页脚表达式指南"));
    setStyleSheet(QStringLiteral(R"QSS(
QDialog {
    background: #f8faf8;
}
QLabel#guideSidebarTitle {
    color: #253431;
    font-size: 16px;
    font-weight: 600;
}
QLabel#guideSidebarSubtitle {
    color: #6e7d74;
    font-size: 12px;
}
QListWidget#guideNav {
    background: #f1f6f2;
    color: #34443d;
    border: 1px solid #dbe4de;
    border-radius: 8px;
    padding: 5px;
    font-size: 13px;
    outline: 0;
}
QListWidget#guideNav::item {
    border-radius: 5px;
    padding: 7px 10px;
}
QListWidget#guideNav::item:hover {
    background: #e7f0ea;
}
QListWidget#guideNav::item:selected {
    background: #dcebe2;
    color: #1d5b4d;
    font-weight: 600;
}
QTextBrowser#guideDocument {
    background: #fffefa;
    color: #253431;
    border: 1px solid #dbe4de;
    border-radius: 8px;
    padding: 8px 14px;
    font-size: 13px;
    selection-background-color: #d8eae0;
    selection-color: #17352b;
}
QPushButton#guideCloseButton {
    background: #2d6454;
    color: #ffffff;
    border: 1px solid #2d6454;
    border-radius: 6px;
    padding: 5px 18px;
    font-size: 13px;
}
QPushButton#guideCloseButton:hover {
    background: #336c5d;
}
)QSS"));
    setModal(false);
    setWindowModality(Qt::NonModal);
    resize(980, 720);
    setMinimumSize(640, 480);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(14, 14, 14, 12);
    layout->setSpacing(10);

    auto* contentRow = new QHBoxLayout;
    contentRow->setSpacing(12);

    auto* sidebar = new QVBoxLayout;
    sidebar->setSpacing(6);
    auto* sidebarTitle = new QLabel(tr("表达式指南"), this);
    sidebarTitle->setObjectName(QStringLiteral("guideSidebarTitle"));
    auto* sidebarSubtitle = new QLabel(tr("页眉 / 页脚通用"), this);
    sidebarSubtitle->setObjectName(QStringLiteral("guideSidebarSubtitle"));
    sidebar->addWidget(sidebarTitle);
    sidebar->addWidget(sidebarSubtitle);

    navigation_ = new QListWidget(this);
    navigation_->setObjectName(QStringLiteral("guideNav"));
    navigation_->setFixedWidth(190);
    navigation_->setSpacing(2);
    navigation_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    const struct {
        const char* label;
        const char* anchor;
    } entries[] = {
        {"快速开始", "quick"},
        {"基本语法", "syntax"},
        {"全部函数", "functions"},
        {"全部变量", "variables"},
        {"常用示例", "examples"},
        {"多端与边界", "limits"},
    };
    for (const auto& entry : entries) {
        auto* item = new QListWidgetItem(QString::fromUtf8(entry.label), navigation_);
        item->setData(Qt::UserRole, QString::fromLatin1(entry.anchor));
        item->setSizeHint(QSize(160, 36));
    }
    sidebar->addWidget(navigation_, 1);
    contentRow->addLayout(sidebar);

    document_ = new QTextBrowser(this);
    document_->setObjectName(QStringLiteral("guideDocument"));
    document_->setOpenLinks(false);
    document_->setOpenExternalLinks(false);
    document_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    document_->setHtml(guideHtml());
    contentRow->addWidget(document_, 1);
    layout->addLayout(contentRow, 1);

    auto* buttons = new QHBoxLayout;
    buttons->addStretch();
    auto* closeButton = new QPushButton(tr("关闭"), this);
    closeButton->setObjectName(QStringLiteral("guideCloseButton"));
    closeButton->setDefault(true);
    buttons->addWidget(closeButton);
    layout->addLayout(buttons);

    connect(navigation_, &QListWidget::currentRowChanged, this, [this](int row) {
        const auto* item = navigation_->item(row);
        if (!item) return;
        const auto anchor = item->data(Qt::UserRole).toString();
        if (!anchor.isEmpty()) document_->scrollToAnchor(anchor);
    });
    connect(closeButton, &QPushButton::clicked, this, &QDialog::accept);
    navigation_->setCurrentRow(0);
}
