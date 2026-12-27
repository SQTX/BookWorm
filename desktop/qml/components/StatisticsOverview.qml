import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Shapes
import QtCharts
import BookWorm
import "../logic/statistics.js" as Stats

Item {
    id: statsPage

    Component.onCompleted: {
        statsProvider.refresh();
    }

    Connections {
        target: statsProvider
        function onDataChanged() { updateCharts(); }
    }

    readonly property var chartColors: [
        "#BB86FC", "#03DAC6", "#CF6679", "#4FC3F7",
        "#81C784", "#FFB74D", "#F06292", "#64B5F6",
        "#AED581", "#FFD54F", "#BA68C8", "#4DD0E1"
    ]

    readonly property var monthLabels: Theme.getMonthLabels()

    // The year the comparisons are about: the filter, or this year without one.
    readonly property int shownYear: statsProvider.selectedYear > 0 ? statsProvider.selectedYear
                                                                    : new Date().getFullYear()
    readonly property var genres: Stats.genres(statsProvider.genreDistribution)

    // Genre chart display mode: "bars" (default), "pie", or "treemap".
    property string genreChartMode: "bars"

    // Squarified treemap layout (Bruls, Huizing & van Wijk). Takes the genre
    // distribution and a WxH box, returns [{x,y,w,h,genre,count,index}] with each
    // tile's area proportional to its count and aspect ratios kept close to 1.
    function squarifyTreemap(data, W, H) {
        if (!data || data.length === 0 || W <= 0 || H <= 0)
            return [];

        var total = 0;
        for (var i = 0; i < data.length; i++)
            total += data[i].count;
        if (total <= 0)
            return [];

        // Scale counts to pixel area, then sort descending — squarify needs the
        // largest first to keep tiles near-square.
        var scale = (W * H) / total;
        var items = [];
        for (var j = 0; j < data.length; j++)
            items.push({ area: data[j].count * scale, genre: data[j].genre,
                         count: data[j].count, index: j });
        items.sort(function (a, b) { return b.area - a.area; });

        var out = [];
        var free = { x: 0, y: 0, w: W, h: H };

        function worst(row, side, extra) {
            var arr = extra ? row.concat([extra]) : row;
            var sum = 0, mn = Infinity, mx = 0;
            for (var k = 0; k < arr.length; k++) {
                var a = arr[k].area;
                sum += a; if (a < mn) mn = a; if (a > mx) mx = a;
            }
            if (sum <= 0) return Infinity;
            var s2 = sum * sum, side2 = side * side;
            return Math.max(side2 * mx / s2, s2 / (side2 * mn));
        }

        function placeRow(row) {
            var side = Math.min(free.w, free.h);
            var sum = 0;
            for (var k = 0; k < row.length; k++) sum += row[k].area;
            var thick = sum / side;   // strip depth, perpendicular to the short side
            if (free.w >= free.h) {
                // Vertical strip on the left; tiles stacked top→bottom.
                var oy = free.y;
                for (var m = 0; m < row.length; m++) {
                    var rh = row[m].area / thick;
                    out.push({ x: free.x, y: oy, w: thick, h: rh,
                               genre: row[m].genre, count: row[m].count, index: row[m].index });
                    oy += rh;
                }
                free.x += thick; free.w -= thick;
            } else {
                // Horizontal strip on top; tiles laid left→right.
                var ox = free.x;
                for (var n = 0; n < row.length; n++) {
                    var rw = row[n].area / thick;
                    out.push({ x: ox, y: free.y, w: rw, h: thick,
                               genre: row[n].genre, count: row[n].count, index: row[n].index });
                    ox += rw;
                }
                free.y += thick; free.h -= thick;
            }
        }

        var row = [];
        var idx = 0;
        while (idx < items.length) {
            var next = items[idx];
            var side = Math.min(free.w, free.h);
            if (row.length === 0 || worst(row, side, next) <= worst(row, side)) {
                row.push(next);
                idx++;
            } else {
                placeRow(row);
                row = [];
            }
        }
        if (row.length > 0)
            placeRow(row);

        return out;
    }

    function monthCount(months, index) {
        return (months && months[index]) ? months[index].count : 0;
    }

    function updateCharts() {
        // ── Update Monthly Bar Chart ──
        var current = [], previous = [], most = 0;
        for (var i = 0; i < 12; i++) {
            current.push(statsPage.monthCount(statsProvider.booksPerMonthCurrentYear, i));
            previous.push(statsPage.monthCount(statsProvider.booksPerMonthPreviousYear, i));
            most = Math.max(most, current[i], previous[i]);
        }
        currentYearBarSet.values = current;
        previousYearBarSet.values = previous;
        var axis = Stats.countAxis(most);
        monthlyCountAxis.max = axis.max;
        monthlyCountAxis.tickCount = axis.ticks;

        // ── Update Genre Pie ──
        genrePie.clear();
        // Not statsPage.genres: this handler may run before that binding updates.
        var gd = Stats.genres(statsProvider.genreDistribution);
        for (var g = 0; g < gd.length; g++) {
            var slice = genrePie.append(gd[g].genre + " (" + gd[g].count + ")", gd[g].count);
            slice.color = statsPage.chartColors[g % statsPage.chartColors.length];
            slice.borderColor = Theme.surface;
            slice.borderWidth = 2;
            slice.labelVisible = true;
            slice.labelColor = Theme.textOnSurface;
            slice.labelFont.pixelSize = Theme.fontSizeSmall;
        }
    }

    Flickable {
        id: scroller
        anchors.fill: parent
        contentWidth: width
        contentHeight: mainColumn.implicitHeight
        clip: true
        flickableDirection: Flickable.VerticalFlick
        boundsBehavior: Flickable.StopAtBounds

        ScrollBar.vertical: PageScrollBar { flickable: scroller }
        WheelScroll {}

        ColumnLayout {
            id: mainColumn
            width: parent.width
            spacing: Theme.spacingLarge

            StatisticsSummary {
                Layout.fillWidth: true
                Layout.leftMargin: Theme.pageMargin
                Layout.rightMargin: Theme.pageMargin
                Layout.topMargin: Theme.spacingLarge
                year: statsPage.shownYear
            }

            // ═══════════════════════════════════
            // Monthly Comparison Chart
            // ═══════════════════════════════════
            Panel {
                Layout.fillWidth: true
                Layout.leftMargin: Theme.pageMargin
                Layout.rightMargin: Theme.pageMargin
                Layout.preferredHeight: 400

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: Theme.spacingLarge
                    spacing: Theme.spacingSmall

                    Text {
                        text: Theme.tr("Monthly Books Read") + " (" + statsPage.shownYear
                              + " vs " + (statsPage.shownYear - 1) + ")"
                              + (monthlyBars.hoveredMonth < 0 ? "" : "  \u00B7  "
                                 + statsPage.monthLabels[monthlyBars.hoveredMonth] + ": "
                                 + statsPage.monthCount(statsProvider.booksPerMonthCurrentYear, monthlyBars.hoveredMonth)
                                 + " vs "
                                 + statsPage.monthCount(statsProvider.booksPerMonthPreviousYear, monthlyBars.hoveredMonth))
                        color: Theme.textSecondary
                        font.pixelSize: Theme.fontSizeMedium
                        font.bold: true
                    }

                    ChartView {
                        id: monthlyChartView
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        antialiasing: true
                        backgroundColor: "transparent"
                        plotAreaColor: "transparent"
                        legend.visible: true
                        legend.alignment: Qt.AlignTop
                        legend.labelColor: Theme.textSecondary
                        legend.font.pixelSize: Theme.fontSizeSmall
                        animationOptions: ChartView.SeriesAnimations
                        margins.top: 0
                        margins.bottom: 0
                        margins.left: 0
                        margins.right: 0

                        // X-axis for bars (category)
                        BarCategoryAxis {
                            id: monthCategoryAxis
                            categories: statsPage.monthLabels
                            labelsColor: Theme.textSecondary
                            labelsFont.pixelSize: 11
                            gridVisible: false
                            lineVisible: false
                        }

                        // Y-axis for bars
                        ValueAxis {
                            id: monthlyCountAxis
                            min: 0
                            max: 5
                            tickCount: 6
                            labelFormat: "%d"
                            labelsColor: Theme.textSecondary
                            labelsFont.pixelSize: 11
                            gridLineColor: Theme.divider
                            lineVisible: false
                        }

                        // Faint dashed lines between the months. Drawn here because the
                        // axis' own grid lines cannot be dashed from QML.
                        Repeater {
                            model: 11

                            Shape {
                                id: monthDivider
                                required property int index
                                x: Math.round(monthlyChartView.plotArea.x
                                              + monthlyChartView.plotArea.width * (index + 1) / 12)
                                y: monthlyChartView.plotArea.y
                                width: 1
                                height: monthlyChartView.plotArea.height

                                ShapePath {
                                    strokeColor: Theme.divider
                                    strokeWidth: 1
                                    strokeStyle: ShapePath.DashLine
                                    dashPattern: [3, 5]
                                    fillColor: "transparent"
                                    startX: 0.5
                                    startY: 0
                                    PathLine { x: 0.5; y: monthDivider.height }
                                }
                            }
                        }

                        BarSeries {
                            id: monthlyBars
                            property int hoveredMonth: -1
                            axisX: monthCategoryAxis
                            axisY: monthlyCountAxis
                            barWidth: 0.7
                            onHovered: (status, index) => hoveredMonth = status ? index : -1

                            BarSet {
                                id: previousYearBarSet
                                label: String(statsPage.shownYear - 1)
                                color: Theme.textSecondary
                                // Surface-coloured, so neighbouring bars keep a gap.
                                borderColor: Theme.surface
                                borderWidth: 2
                            }
                            BarSet {
                                id: currentYearBarSet
                                label: String(statsPage.shownYear)
                                color: Theme.primary
                                borderColor: Theme.surface
                                borderWidth: 2
                            }
                        }
                    }

                    // Empty state
                    Text {
                        visible: {
                            var cur = statsProvider.booksPerMonthCurrentYear;
                            var prev = statsProvider.booksPerMonthPreviousYear;
                            var total = 0;
                            for (var i = 0; i < 12; i++) {
                                total += ((cur && cur[i]) ? cur[i].count : 0);
                                total += ((prev && prev[i]) ? prev[i].count : 0);
                            }
                            return total === 0;
                        }
                        text: Theme.tr("No monthly data yet")
                        color: Theme.textSecondary
                        font.italic: true
                        Layout.alignment: Qt.AlignHCenter
                    }
                }
            }

            StatisticsLists {
                Layout.fillWidth: true
                Layout.leftMargin: Theme.pageMargin
                Layout.rightMargin: Theme.pageMargin
            }

            // ═══════════════════════════════════
            // Genre Distribution (bars / pie / treemap)
            // ═══════════════════════════════════
            Panel {
                Layout.fillWidth: true
                Layout.leftMargin: Theme.pageMargin
                Layout.rightMargin: Theme.pageMargin
                implicitHeight: genreColumn.implicitHeight + Theme.spacingLarge * 2

                ColumnLayout {
                    id: genreColumn
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: Theme.spacingLarge
                    spacing: Theme.spacingMedium

                    // Header: title + chart-type switcher
                    RowLayout {
                        Layout.fillWidth: true
                        Layout.bottomMargin: 2
                        spacing: Theme.spacingMedium

                        Text {
                            Layout.fillWidth: true
                            text: Theme.tr("Genre Distribution")
                                  + (statsPage.genres.length === 0 ? "" : "  \u00B7  "
                                     + Stats.leadingGenres(statsPage.genres) + ": "
                                     + Theme.books(statsPage.genres[0].count))
                            color: Theme.textSecondary
                            font.pixelSize: Theme.fontSizeMedium
                            font.bold: true
                            elide: Text.ElideRight
                        }

                        Repeater {
                            model: [
                                { key: "Bars",    value: "bars" },
                                { key: "Pie",     value: "pie" },
                                { key: "Treemap", value: "treemap" }
                            ]

                            Chip {
                                required property var modelData
                                text: Theme.tr(modelData.key)
                                selected: statsPage.genreChartMode === modelData.value
                                onClicked: statsPage.genreChartMode = modelData.value
                            }
                        }
                    }

                    // ── View: horizontal bars ──
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: Theme.spacingMedium
                        visible: statsPage.genreChartMode === "bars"
                                 && statsPage.genres.length > 0

                        Repeater {
                            model: statsPage.genres

                            RowLayout {
                                required property var modelData
                                required property int index
                                Layout.fillWidth: true
                                spacing: Theme.spacingMedium

                                Text {
                                    Layout.preferredWidth: 150
                                    text: modelData.genre
                                    color: Theme.textOnSurface
                                    font.pixelSize: Theme.fontSizeMedium
                                    elide: Text.ElideRight
                                }

                                Rectangle {
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: 16
                                    radius: 4
                                    color: Theme.surfaceVariant

                                    Rectangle {
                                        id: genreBarFill
                                        // One colour: the bars differ in length, not in kind.
                                        readonly property color baseColor: Theme.primary
                                        width: {
                                            var maxCount = 1;
                                            var data = statsPage.genres;
                                            for (var i = 0; i < data.length; i++)
                                                if (data[i].count > maxCount) maxCount = data[i].count;
                                            return Math.max(4, parent.width * (modelData.count / maxCount));
                                        }
                                        height: parent.height
                                        radius: 4
                                        // Brighten on hover.
                                        color: genreBarHover.containsMouse ? Qt.lighter(baseColor, 1.25) : baseColor

                                        Behavior on width { NumberAnimation { duration: 400; easing.type: Easing.OutCubic } }
                                        Behavior on color { ColorAnimation { duration: 150 } }
                                    }

                                    MouseArea {
                                        id: genreBarHover
                                        anchors.fill: parent
                                        hoverEnabled: true
                                    }
                                }

                                Text {
                                    Layout.preferredWidth: 35
                                    text: modelData.count
                                    color: Theme.textOnSurface
                                    font.pixelSize: Theme.fontSizeMedium
                                    font.bold: true
                                    horizontalAlignment: Text.AlignRight
                                }
                            }
                        }
                    }

                    // ── View: pie chart ──
                    ChartView {
                        id: genrePieView
                        Layout.fillWidth: true
                        Layout.preferredHeight: 400
                        visible: statsPage.genreChartMode === "pie"
                                 && statsPage.genres.length > 0
                        antialiasing: true
                        backgroundColor: "transparent"
                        legend.visible: false
                        margins.top: 10
                        margins.bottom: 10
                        margins.left: 10
                        margins.right: 10

                        PieSeries {
                            id: genrePie
                            size: 0.8
                            holeSize: 0.35
                            onHovered: (slice, state) => {
                                slice.explodeDistanceFactor = 0.08;
                                slice.exploded = state;
                            }
                        }
                    }

                    // ── View: squarified treemap ──
                    Item {
                        id: treemapView
                        Layout.fillWidth: true
                        Layout.preferredHeight: 460
                        visible: statsPage.genreChartMode === "treemap"
                                 && statsPage.genres.length > 0

                        Repeater {
                            model: statsPage.squarifyTreemap(statsPage.genres,
                                                             treemapView.width, treemapView.height)

                            Rectangle {
                                id: treemapTile
                                required property var modelData
                                readonly property color baseColor: statsPage.chartColors[modelData.index % statsPage.chartColors.length]
                                x: modelData.x
                                y: modelData.y
                                width: modelData.w
                                height: modelData.h
                                color: tileHover.containsMouse ? Qt.lighter(baseColor, 1.18) : baseColor
                                border.width: tileHover.containsMouse ? 2 : 1
                                border.color: tileHover.containsMouse ? Theme.textOnSurface : Theme.surface
                                // Lift the hovered tile above its neighbours and grow it a touch.
                                z: tileHover.containsMouse ? 1 : 0
                                scale: tileHover.containsMouse ? 1.04 : 1.0
                                Behavior on scale { NumberAnimation { duration: 130; easing.type: Easing.OutCubic } }
                                Behavior on color { ColorAnimation { duration: 130 } }

                                MouseArea {
                                    id: tileHover
                                    anchors.fill: parent
                                    hoverEnabled: true
                                }

                                // Full label (genre + count) when the tile is roomy.
                                Column {
                                    anchors.centerIn: parent
                                    width: parent.width - 8
                                    spacing: 0
                                    visible: parent.width > 46 && parent.height > 30

                                    Text {
                                        width: parent.width
                                        text: parent.parent.modelData.genre
                                        color: "#1A1A1A"
                                        font.pixelSize: Theme.fontSizeSmall
                                        font.bold: true
                                        elide: Text.ElideRight
                                        horizontalAlignment: Text.AlignHCenter
                                    }

                                    Text {
                                        width: parent.width
                                        text: parent.parent.modelData.count
                                        color: "#1A1A1A"
                                        font.pixelSize: Theme.fontSizeSmall
                                        horizontalAlignment: Text.AlignHCenter
                                    }
                                }

                                // Count only, for tiles too small for the full label.
                                Text {
                                    anchors.centerIn: parent
                                    visible: parent.width > 22 && parent.height > 16
                                             && !(parent.width > 46 && parent.height > 30)
                                    text: parent.modelData.count
                                    color: "#1A1A1A"
                                    font.pixelSize: 10
                                }
                            }
                        }
                    }

                    // Empty state (shared by every mode)
                    Text {
                        visible: statsPage.genres.length === 0
                        text: Theme.tr("No genre data yet")
                        color: Theme.textSecondary
                        font.italic: true
                        Layout.alignment: Qt.AlignHCenter
                        Layout.topMargin: Theme.spacingMedium
                    }
                }
            }

            // Bottom spacer
            Item { Layout.preferredHeight: Theme.spacingLarge }
        }
    }
}
