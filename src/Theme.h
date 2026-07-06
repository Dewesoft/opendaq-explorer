#pragma once
#include <QString>
#include <QColor>

namespace Theme {

// ── Global theme state ────────────────────────────────────────────────
inline bool& _isDark() { static bool s = true; return s; }
inline void  setDark(bool d)  { _isDark() = d; }
inline bool  isDark()         { return _isDark(); }

// ── Semantic colour palette ─────────────────────────────────────────
inline QColor accentColor()  { return _isDark() ? QColor("#F97316") : QColor("#1E6EBF"); }
inline QColor deviceItemFg() { return accentColor(); }
inline QColor folderItemFg() { return _isDark() ? QColor("#AAAAAA") : QColor("#607D8B"); }
inline QColor containerBg()  { return _isDark() ? QColor("#1A1A1A") : QColor("#FFFFFF"); }
inline QColor panelBg()      { return _isDark() ? QColor("#1E1E1E") : QColor("#F5F7FA"); }
inline QColor panelHeader()  { return _isDark() ? QColor("#242424") : QColor("#E8EFF8"); }
inline QColor panelBorder()  { return _isDark() ? QColor("#333333") : QColor("#C8D6E5"); }
inline QColor plotArea()     { return _isDark() ? QColor("#242424") : QColor("#F5F7FA"); }
inline QColor plotBorder()   { return _isDark() ? QColor("#444444") : QColor("#C8D6E5"); }
inline QColor gridMajor()    { return _isDark() ? QColor("#3A3A3A") : QColor("#D8E5F5"); }
inline QColor gridMinor()    { return _isDark() ? QColor("#2A2A2A") : QColor("#EAF0FA"); }
inline QColor axisLabel()    { return _isDark() ? QColor("#AAAAAA") : QColor("#607D8B"); }
inline QColor subtleText()   { return _isDark() ? QColor("#888888") : QColor("#90A4AE"); }
inline QColor mutedText()    { return _isDark() ? QColor("#666666") : QColor("#90A4AE"); }
inline QColor textColor()    { return _isDark() ? QColor("#EEEEEE") : QColor("#1A1A2E"); }
inline QColor errorBg()      { return _isDark() ? QColor("#3A1A1A") : QColor("#FFF0F0"); }
inline QColor errorFg()      { return _isDark() ? QColor("#FF6B6B") : QColor("#CC0000"); }
inline QColor errorBorder()  { return _isDark() ? QColor("#552222") : QColor("#FFAAAA"); }
inline QColor rowAltBg()     { return _isDark() ? QColor("#242424") : QColor("#EEF4FF"); }
// Tree selection: dark-orange body + light-orange edge in dark mode; dark-blue
// body + light-blue edge in light mode. (Body must match the ::item:selected
// background in the stylesheet below.)
inline QColor treeSelBody()  { return _isDark() ? QColor("#3A1B07") : QColor("#15487B"); }
inline QColor treeSelEdge()  { return _isDark() ? QColor("#F79A4B") : QColor("#6EA8DC"); }


inline QString darkStyleSheet()
{
    return R"(
/* ===== Global ===== */
QWidget {
    background-color: #1A1A1A;
    color: #EEEEEE;
    font-family: "Segoe UI", Arial, sans-serif;
    font-size: 10pt;
}

/* ===== QMainWindow / central ===== */
QMainWindow {
    background-color: #1A1A1A;
}

/* ===== QTabWidget ===== */
QTabWidget::pane {
    border: none;
    background: #1A1A1A;
}
QTabBar::tab {
    background: #242424;
    color: #AAAAAA;
    padding: 8px 20px;
    border: none;
    border-bottom: 2px solid transparent;
    font-size: 11pt;
}
QTabBar::tab:selected {
    color: #F97316;
    border-bottom: 2px solid #F97316;
    background: #1A1A1A;
}
QTabBar::tab:hover {
    color: #EEEEEE;
}

/* ===== QListWidget ===== */
QListWidget {
    background: #1A1A1A;
    border: none;
    outline: none;
}
QListWidget::item {
    padding: 10px 12px;
    border-bottom: 1px solid #2A2A2A;
    border-radius: 4px;
}
QListWidget::item:selected {
    background: #2A2A2A;
    color: #EEEEEE;
}
QListWidget::item:hover {
    background: #222222;
}

/* ===== QSplitter ===== */
QSplitter::handle {
    background: #2A2A2A;
    width: 3px;
}

/* ===== QTreeWidget ===== */
QTreeWidget {
    background: #1A1A1A;
    alternate-background-color: #1E1E1E;
    border: none;
    outline: none;
    show-decoration-selected: 1;
}
QTreeWidget::item {
    padding: 4px 8px;
    /* Reserve the border in every state so applying it on :selected does not
       change the box model and shift the row. Top/bottom carry the visible
       selection outline; left/right stay transparent so there are no inner
       vertical lines and the band reads as one uniform box. */
    border-top: 1px solid transparent;
    border-bottom: 1px solid transparent;
    border-left: 1px solid transparent;
    border-right: 1px solid transparent;
}
QTreeWidget::item:selected {
    background: #3A1B07;               /* dark orange body */
    color: #FFFFFF;
}
/* NOTES:
   - The branch/indentation column is intentionally NOT styled here — doing so
     makes Qt drop the expand/collapse arrow. Its selection fill comes from the
     widget's palette Highlight (set to the same dark orange in ConfigurationTab),
     which keeps arrows drawn normally and removes the default blue.
   - The light-orange top/bottom edge spans the FULL row (branch included) and is
     drawn in DeviceTreeWidget::drawRow(), not via a border here (a ::item border
     would only cover the cell, not the indentation). */

/* ===== QLabel ===== */
QLabel {
    background: transparent;
    color: #EEEEEE;
}

/* ===== QScrollBar ===== */
QScrollBar:vertical {
    background: #1A1A1A;
    width: 8px;
}
QScrollBar::handle:vertical {
    background: #444444;
    border-radius: 4px;
    min-height: 20px;
}
QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical {
    height: 0px;
}
QScrollBar:horizontal {
    background: #1A1A1A;
    height: 8px;
}
QScrollBar::handle:horizontal {
    background: #444444;
    border-radius: 4px;
    min-width: 20px;
}
QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal {
    width: 0px;
}

/* ===== QPushButton ===== */
QPushButton {
    background: #2A2A2A;
    color: #EEEEEE;
    border: 1px solid #444444;
    border-radius: 4px;
    padding: 4px 14px;
}
QPushButton:hover {
    border-color: #F97316;
}
QPushButton:pressed {
    background: #1A1A1A;
}

/* ===== QComboBox ===== */
QComboBox {
    background: #2A2A2A;
    border: 1px solid #444444;
    border-radius: 4px;
    padding: 3px 8px;
    color: #EEEEEE;
    min-width: 120px;
}
QComboBox::drop-down {
    border: none;
    width: 20px;
}
QComboBox QAbstractItemView {
    background: #2A2A2A;
    border: 1px solid #444444;
    color: #EEEEEE;
    outline: none;
}
QComboBox QAbstractItemView::item {
    padding: 4px 8px;
}
/* Item-view ::item borders aren't reliably painted by the default delegate, so the
   highlighted item uses a solid bright fill (matching QMenu::item:selected) rather
   than a body+edge box — clearly marks which item will be selected. */
QComboBox QAbstractItemView::item:selected {
    background: #F97316;
    color: #000000;
}

/* ===== QLineEdit / QSpinBox / QDoubleSpinBox ===== */
QLineEdit, QSpinBox, QDoubleSpinBox {
    background: #2A2A2A;
    border: 1px solid #444444;
    border-radius: 4px;
    padding: 3px 6px;
    color: #EEEEEE;
}
QLineEdit:focus, QSpinBox:focus, QDoubleSpinBox:focus {
    border-color: #F97316;
}

/* ===== QCheckBox ===== */
QCheckBox {
    color: #EEEEEE;
    spacing: 6px;
}
QCheckBox::indicator {
    width: 14px;
    height: 14px;
    border: 1px solid #555555;
    border-radius: 3px;
    background: #2A2A2A;
}
QCheckBox::indicator:checked {
    background: #F97316;
    border-color: #F97316;
}

/* ===== QGroupBox ===== */
QGroupBox {
    border: 1px solid #333333;
    border-radius: 6px;
    margin-top: 10px;
    padding-top: 6px;
    color: #EEEEEE;
}
QGroupBox::title {
    subcontrol-origin: margin;
    left: 10px;
    color: #AAAAAA;
}

/* ===== QFrame lines ===== */
QFrame[frameShape="4"], QFrame[frameShape="5"] {
    color: #2A2A2A;
}

/* ===== QHeaderView ===== */
QHeaderView::section {
    background: #242424;
    color: #AAAAAA;
    border: none;
    border-bottom: 1px solid #333333;
    padding: 4px 8px;
}

/* ===== QMenu ===== */
QMenu {
    background: #242424;
    color: #EEEEEE;
    border: 1px solid #444444;
}
QMenu::item {
    padding: 4px 24px 4px 12px;
    border: 1px solid transparent;   /* reserve so the selected border doesn't shift text */
}
QMenu::item:selected {
    background: #3A1B07;              /* darker orange body (matches tree/combo) */
    color: #FFFFFF;
    border: 1px solid #F79A4B;        /* lighter orange edge */
}
QMenu::item:disabled {
    color: #666666;
}

/* ===== QToolButton ===== */
QToolButton {
    background: #2A2A2A;
    color: #F97316;
    border: none;
    padding: 2px 4px;
}
QToolButton:hover {
    background: #3A3A3A;
}

/* ===== QScrollArea ===== */
QScrollArea {
    border: none;
}

/* ===== Disabled / read-only state ===== */
*:disabled {
    color: #666666;
}
QLineEdit:read-only,
QSpinBox:disabled, QDoubleSpinBox:disabled,
QComboBox:disabled {
    background: #2A2A2A;
    color: #666666;
}

/* ===== QSplitter handle hover ===== */
QSplitter::handle:hover {
    background: #F97316;
}
)";
}

inline QString lightStyleSheet()
{
    return R"(
/* ===== Global ===== */
QWidget {
    background-color: #F5F7FA;
    color: #1A1A2E;
    font-family: "Segoe UI", Arial, sans-serif;
    font-size: 10pt;
}

/* ===== QMainWindow / central ===== */
QMainWindow {
    background-color: #F5F7FA;
}

/* ===== QTabWidget ===== */
QTabWidget::pane {
    border: none;
    background: #F5F7FA;
}
QTabBar::tab {
    background: #E8EFF8;
    color: #607D8B;
    padding: 8px 20px;
    border: none;
    border-bottom: 2px solid transparent;
    font-size: 11pt;
}
QTabBar::tab:selected {
    color: #1E6EBF;
    border-bottom: 2px solid #1E6EBF;
    background: #F5F7FA;
}
QTabBar::tab:hover {
    color: #1A1A2E;
    background: #DDE8F5;
}

/* ===== QListWidget ===== */
QListWidget {
    background: #FFFFFF;
    border: 1px solid #C8D6E5;
    border-radius: 4px;
    outline: none;
}
QListWidget::item {
    padding: 10px 12px;
    border-bottom: 1px solid #EAF0FA;
    border-radius: 4px;
}
QListWidget::item:selected {
    background: #DBEAFE;
    color: #1E6EBF;
}
QListWidget::item:hover {
    background: #EEF4FF;
}

/* ===== QSplitter ===== */
QSplitter::handle {
    background: #C8D6E5;
    width: 3px;
}

/* ===== QTreeWidget ===== */
QTreeWidget {
    background: #FFFFFF;
    alternate-background-color: #F5F7FA;
    border: 1px solid #C8D6E5;
    border-radius: 4px;
    outline: none;
    show-decoration-selected: 1;
}
QTreeWidget::item {
    padding: 4px 8px;
    /* See dark-theme notes: border reserved on all sides; top/bottom carry the
       visible selection outline, left/right stay transparent. */
    border-top: 1px solid transparent;
    border-bottom: 1px solid transparent;
    border-left: 1px solid transparent;
    border-right: 1px solid transparent;
}
QTreeWidget::item:selected {
    background: #15487B;               /* dark blue body (light theme) */
    color: #FFFFFF;
}
/* Branch column not styled (keeps arrows); selection fill comes from the palette
   Highlight set in ConfigurationTab. Full-width top/bottom edge is drawn in
   DeviceTreeWidget::drawRow(). */

/* ===== QLabel ===== */
QLabel {
    background: transparent;
    color: #1A1A2E;
}

/* ===== QScrollBar ===== */
QScrollBar:vertical {
    background: #EAF0FA;
    width: 8px;
}
QScrollBar::handle:vertical {
    background: #90A4AE;
    border-radius: 4px;
    min-height: 20px;
}
QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical {
    height: 0px;
}
QScrollBar:horizontal {
    background: #EAF0FA;
    height: 8px;
}
QScrollBar::handle:horizontal {
    background: #90A4AE;
    border-radius: 4px;
    min-width: 20px;
}
QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal {
    width: 0px;
}

/* ===== QPushButton ===== */
QPushButton {
    background: #E8EFF8;
    color: #1A1A2E;
    border: 1px solid #C8D6E5;
    border-radius: 4px;
    padding: 4px 14px;
}
QPushButton:hover {
    border-color: #1E6EBF;
    background: #DDE8F5;
}
QPushButton:pressed {
    background: #C8D6E5;
}

/* ===== QComboBox ===== */
QComboBox {
    background: #FFFFFF;
    border: 1px solid #C8D6E5;
    border-radius: 4px;
    padding: 3px 8px;
    color: #1A1A2E;
    min-width: 120px;
}
QComboBox::drop-down {
    border: none;
    width: 20px;
}
QComboBox QAbstractItemView {
    background: #FFFFFF;
    border: 1px solid #C8D6E5;
    color: #1A1A2E;
    outline: none;
}
QComboBox QAbstractItemView::item {
    padding: 4px 8px;
}
/* Solid bright fill (matches QMenu::item:selected); ::item borders aren't reliably
   painted in item views. */
QComboBox QAbstractItemView::item:selected {
    background: #1E6EBF;
    color: #FFFFFF;
}

/* ===== QLineEdit / QSpinBox / QDoubleSpinBox ===== */
QLineEdit, QSpinBox, QDoubleSpinBox {
    background: #FFFFFF;
    border: 1px solid #C8D6E5;
    border-radius: 4px;
    padding: 3px 6px;
    color: #1A1A2E;
}
QLineEdit:focus, QSpinBox:focus, QDoubleSpinBox:focus {
    border-color: #1E6EBF;
}

/* ===== QCheckBox ===== */
QCheckBox {
    color: #1A1A2E;
    spacing: 6px;
}
QCheckBox::indicator {
    width: 14px;
    height: 14px;
    border: 1px solid #C8D6E5;
    border-radius: 3px;
    background: #FFFFFF;
}
QCheckBox::indicator:checked {
    background: #1E6EBF;
    border-color: #1E6EBF;
}

/* ===== QGroupBox ===== */
QGroupBox {
    border: 1px solid #C8D6E5;
    border-radius: 6px;
    margin-top: 10px;
    padding-top: 6px;
    color: #1A1A2E;
}
QGroupBox::title {
    subcontrol-origin: margin;
    left: 10px;
    color: #607D8B;
}

/* ===== QFrame lines ===== */
QFrame[frameShape="4"], QFrame[frameShape="5"] {
    color: #C8D6E5;
}

/* ===== QHeaderView ===== */
QHeaderView::section {
    background: #E8EFF8;
    color: #607D8B;
    border: none;
    border-bottom: 1px solid #C8D6E5;
    padding: 4px 8px;
}

/* ===== QMenu ===== */
QMenu {
    background: #FFFFFF;
    color: #1A1A2E;
    border: 1px solid #C8D6E5;
}
QMenu::item {
    padding: 4px 24px 4px 12px;
    border: 1px solid transparent;   /* reserve so the selected border doesn't shift text */
}
QMenu::item:selected {
    background: #15487B;             /* darker blue body (matches tree/combo) */
    color: #FFFFFF;
    border: 1px solid #6EA8DC;       /* lighter blue edge */
}
QMenu::item:disabled {
    color: #90A4AE;
}

/* ===== QToolButton ===== */
QToolButton {
    background: #E8EFF8;
    color: #1E6EBF;
    border: none;
    padding: 2px 4px;
}
QToolButton:hover {
    background: #DDE8F5;
}

/* ===== QScrollArea ===== */
QScrollArea {
    border: none;
}

/* ===== Disabled / read-only state ===== */
*:disabled {
    color: #90A4AE;
}
QLineEdit:read-only,
QSpinBox:disabled, QDoubleSpinBox:disabled,
QComboBox:disabled {
    background: #E8EFF8;
    color: #90A4AE;
}

/* ===== QSplitter handle hover ===== */
QSplitter::handle:hover {
    background: #1E6EBF;
}
)";
}

} // namespace Theme
