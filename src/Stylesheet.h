/**********************************************************************
XyGrib: meteorological GRIB file viewer
Created by David Gal

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program.  If not, see <http://www.gnu.org/licenses/>.
***********************************************************************/
#ifndef STYLESHEET_H
#define STYLESHEET_H

inline QString mainWindowStyle(bool dark)
{
    return QStringLiteral(R"(
        QMainWindow#workspace, #mapFrame, #BoardPanel, #ColorScaleWidget,
        #BoardPanel QScrollArea, #BoardPanel QWidget#qt_scrollarea_viewport, #weatherReadings {
            background:%1; color:%2;
        }
        QMainWindow#workspace::separator {background:%3;width:1px;height:1px;}
        #mainToolBar {background:qlineargradient(x1:0,y1:0,x2:0,y2:1,stop:0 %4,stop:1 %1);
                      border:0;border-bottom:1px solid %3;padding:6px;spacing:3px;}
        #mainToolBar::separator {background:%3;width:1px;margin:6px 5px;}
        #mainToolBar QToolButton, #mapZoom QToolButton {
            color:%2;background:transparent;border:1px solid transparent;
            border-radius:0px;padding:5px 7px;min-height:21px;
        }
        #mainToolBar QToolButton#qt_toolbar_ext_button {padding:0;}
        #mainToolBar QToolButton:hover, #mapZoom QToolButton:hover {background:%5;}
        #mainToolBar QToolButton:checked, #mapZoom QToolButton:pressed {background:#086cdb;color:white;}
        #mainToolBar QToolButton:disabled, #mapBadge QComboBox:disabled {color:%6;}
        #mapStyleSelect, #mapThemeSelect, #mapBadge QComboBox {background:%4;color:%2;border:1px solid %3;
                                border-radius:0px;padding:6px 10px;}
        #mapStyleSelect QAbstractItemView, #mapThemeSelect QAbstractItemView, #mapBadge QComboBox QAbstractItemView {background:%4;color:%2;selection-background-color:#086cdb;selection-color:white;}
        #mapBadge QLabel {color:%2;font-weight:600;}
        #mapBadge QToolButton {background:transparent;color:%2;font-size:20px;border-radius:0px;padding:2px 6px;}
        #mapBadge QToolButton:hover {background:%5;}
        #mapBadge QToolButton:disabled {color:%6;}
        #mapBadge, #mapZoom, #BoardPanel {background:%7;border:1px solid %3;border-radius:0px;}
        #mapZoom QToolButton {font-size:21px;padding:0;}
        #BoardPanel QLabel#weatherTitle {font-weight:600;padding:8px 10px;}
        #BoardPanel QScrollArea, #BoardPanel QWidget#qt_scrollarea_viewport, #weatherReadings,
        #ColorScaleWidget {background:transparent;}
        #BoardPanel QFrame#reading {background:%4;border:1px solid %3;border-radius:0px;padding:4px;}
        #BoardPanel QScrollBar:vertical {background:%1;width:10px;margin:0;}
        #BoardPanel QScrollBar::handle:vertical {background:%6;min-height:26px;border-radius:4px;}
        #BoardPanel QScrollBar::add-line:vertical,#BoardPanel QScrollBar::sub-line:vertical {height:0;}
        #BoardPanel QScrollBar::add-page:vertical,#BoardPanel QScrollBar::sub-page:vertical {background:none;}
        #BoardPanel QLabel {color:%2;background:transparent;border:0;}
        #BoardPanel QLabel[readingValue="true"] {color:%8;font-weight:600;}
        #mapStatus {background:%1;color:%2;border-top:1px solid %3;padding:3px 6px;}
        #mapStatus::item {border:0;}
        #mapTime QSlider::groove:horizontal {height:4px;background:%3;border-radius:2px;}
        #mapTime QSlider::sub-page:horizontal {background:#268aff;border-radius:2px;}
        #mapTime QSlider::handle:horizontal {width:14px;margin:-6px 0;background:#0876ef;
                                            border:2px solid white;border-radius:8px;}
    )").arg(dark ? "#142030" : "#ebf2fa",dark ? "#e9f2ff" : "#122b4a",
             dark ? "#34465b" : "#c5d4e5",dark ? "#1e3045" : "#fafcff",
             dark ? "#314b69" : "#d6e7fa",dark ? "#8596ae" : "#728299",
             dark ? "rgba(14,28,44,220)" : "rgba(248,252,255,225)",
             dark ? "#89d9ff" : "#0058a9");
}
#endif
