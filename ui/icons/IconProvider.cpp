#include "icons/IconProvider.hpp"
#include <QPainter>
#include <QPixmap>
#include <QSvgRenderer>

namespace openpdf::ui {

namespace {

const char* svgBodyFor(AppIcon id) {
    switch (id) {
    case AppIcon::Home:
        return R"(<path d="M3 10.5L12 3l9 7.5V20a1 1 0 0 1-1 1h-5v-6H9v6H4a1 1 0 0 1-1-1z"/>)";
    case AppIcon::Folder:
        return R"(<path d="M3 6a2 2 0 0 1 2-2h4l2 2h8a2 2 0 0 1 2 2v10a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2z"/>)";
    case AppIcon::Import:
        return R"(<path d="M12 3v12m0 0l-4-4m4 4l4-4M4 17v2a2 2 0 0 0 2 2h12a2 2 0 0 0 2-2v-2"/>)";
    case AppIcon::Search:
        return R"(<circle cx="11" cy="11" r="7"/><path d="M21 21l-4.35-4.35"/>)";
    case AppIcon::Bookmark:
        return R"(<path d="M6 3h12a1 1 0 0 1 1 1v17l-7-4-7 4V4a1 1 0 0 1 1-1z"/>)";
    case AppIcon::Pages:
        return R"(<rect x="7" y="7" width="13" height="14" rx="2"/><path d="M4 17V5a2 2 0 0 1 2-2h10"/>)";
    case AppIcon::Outline:
        return R"(<path d="M4 6h16M8 12h12M8 18h12M4 12h.01M4 18h.01"/>)";
    case AppIcon::Attachments:
        return R"(<path d="M21.44 11.05l-9.19 9.19a6 6 0 0 1-8.49-8.49l9.19-9.19a4 4 0 0 1 5.66 5.66l-9.2 9.19a2 2 0 0 1-2.83-2.83l8.49-8.48"/>)";
    case AppIcon::Inspector:
        return R"(<rect x="3" y="4" width="18" height="16" rx="2"/><path d="M15 4v16"/>)";
    case AppIcon::ZoomIn:
        return R"(<circle cx="11" cy="11" r="7"/><path d="M21 21l-4.35-4.35M11 8v6M8 11h6"/>)";
    case AppIcon::ZoomOut:
        return R"(<circle cx="11" cy="11" r="7"/><path d="M21 21l-4.35-4.35M8 11h6"/>)";
    case AppIcon::FitWidth:
        return R"(<rect x="3" y="5" width="18" height="14" rx="2"/><path d="M7 12h10M9 10l-2 2 2 2M15 10l2 2-2 2"/>)";
    case AppIcon::FitPage:
        return R"(<rect x="5" y="3" width="14" height="18" rx="2"/><path d="M12 7v10M10 9l2-2 2 2M10 15l2 2 2-2"/>)";
    case AppIcon::Rotate:
        return R"(<path d="M21 12a9 9 0 1 1-3-6.7L21 8"/><path d="M21 3v5h-5"/>)";
    case AppIcon::Fullscreen:
        return R"(<path d="M4 9V4h5M20 9V4h-5M4 15v5h5M20 15v5h-5"/>)";
    case AppIcon::Theme:
        return R"(<circle cx="12" cy="12" r="4"/><path d="M12 2v2M12 20v2M4.93 4.93l1.41 1.41M17.66 17.66l1.41 1.41M2 12h2M20 12h2M4.93 19.07l1.41-1.41M17.66 6.34l1.41-1.41"/>)";
    case AppIcon::PanelLeft:
        return R"(<rect x="3" y="4" width="18" height="16" rx="2"/><path d="M9 4v16"/>)";
    case AppIcon::PanelRight:
        return R"(<rect x="3" y="4" width="18" height="16" rx="2"/><path d="M15 4v16"/>)";
    }
    return "";
}

} // namespace

QIcon IconProvider::icon(AppIcon id, const QColor& color, int /*size*/) {
    const QString svg = QString(
        R"(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" fill="none" stroke="%1" stroke-width="2" stroke-linecap="round" stroke-linejoin="round">%2</svg>)")
        .arg(color.name(), QString::fromUtf8(svgBodyFor(id)));

    QSvgRenderer renderer(svg.toUtf8());
    QIcon out;
    for (const int px : {16, 20, 24, 32, 48}) {
        QPixmap pm(px, px);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing, true);
        renderer.render(&p);
        out.addPixmap(pm);
    }
    return out;
}

} // namespace openpdf::ui
