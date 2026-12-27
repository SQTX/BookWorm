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
        // ── Update Pie Chart ──
        libraryPie.clear();
        var sd = statsProvider.statusDistribution;
        var readCount = sd.read || 0;
        var readingCount = sd.reading || 0;
        var plannedCount = sd.planned || 0;

        if (readCount > 0) {
            var s1 = libraryPie.append(Theme.tr("Read") + " (" + readCount + ")", readCount);
            s1.color = Theme.statusRead;
            s1.borderColor = Theme.surface;
            s1.borderWidth = 2;
            s1.labelVisible = true;
            s1.labelColor = Theme.textOnSurface;
            s1.labelFont.pixelSize = Theme.fontSizeSmall;
        }
        if (readingCount > 0) {
            var s2 = libraryPie.append(Theme.tr("Reading") + " (" + readingCount + ")", readingCount);
            s2.color = Theme.statusReading;
            s2.borderColor = Theme.surface;
            s2.borderWidth = 2;
            s2.labelVisible = true;
            s2.labelColor = Theme.textOnSurface;
            s2.labelFont.pixelSize = Theme.fontSizeSmall;
        }
        if (plannedCount > 0) {
            var s3 = libraryPie.append(Theme.tr("Planned") + " (" + plannedCount + ")", plannedCount);
            s3.color = Theme.statusPlanned;
            s3.borderColor = Theme.surface;
            s3.borderWidth = 2;
            s3.labelVisible = true;
            s3.labelColor = Theme.textOnSurface;
            s3.labelFont.pixelSize = Theme.fontSizeSmall;
        }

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

            YearSummary {
                Layout.fillWidth: true
                Layout.leftMargin: Theme.pageMargin
                Layout.rightMargin: Theme.pageMargin
                Layout.topMargin: Theme.spacingLarge
                year: statsPage.shownYear
                booksPerYear: statsProvider.booksPerYear
            }

            // ═══════════════════════════════════
            // Section 1: Summary Cards
            // ═══════════════════════════════════
            RowLayout {
                Layout.fillWidth: true
                Layout.leftMargin: Theme.pageMargin
                Layout.rightMargin: Theme.pageMargin
                spacing: Theme.spacingMedium

                StatCard {
                    Layout.fillWidth: true
                    value: statsProvider.totalBooks
                    label: Theme.tr("Total Books")
                    accent: Theme.primary
                }

                StatCard {
                    Layout.fillWidth: true
                    value: statsProvider.totalBooksRead
                    label: Theme.tr("Books Read")
                    accent: Theme.statusRead
                }

                StatCard {
                    Layout.fillWidth: true
                    value: statsProvider.totalPagesRead
                    label: Theme.tr("Pages Read")
                    accent: Theme.secondary
                }

                StatCard {
                    Layout.fillWidth: true
                    value: statsProvider.averagePagesPerBook > 0
                           ? Math.round(statsProvider.averagePagesPerBook)
                           : "\u2014"
                    label: Theme.tr("Avg Pages/Book")
                    accent: Theme.statusReading
                }
            }

            // ═══════════════════════════════════
            // Section 2: Library Composition + Rating
            // ═══════════════════════════════════
            RowLayout {
                Layout.fillWidth: true
                Layout.leftMargin: Theme.pageMargin
                Layout.rightMargin: Theme.pageMargin
                Layout.preferredHeight: 400
                spacing: Theme.spacingLarge

                // ── Pie Chart: Library Composition ──
                Rectangle {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    radius: Theme.radiusCard
                    color: Theme.surface

                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: Theme.cardPadding
                        spacing: 0

                        Text {
                            text: Theme.tr("Library Composition")
                            color: Theme.textSecondary
                            font.pixelSize: Theme.fontSizeMedium
                            font.bold: true
                        }

                        ChartView {
                            id: pieChartView
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            antialiasing: true
                            backgroundColor: "transparent"
                            plotAreaColor: "transparent"
                            legend.visible: true
                            legend.alignment: Qt.AlignBottom
                            legend.labelColor: Theme.textSecondary
                            legend.font.pixelSize: Theme.fontSizeSmall
                            animationOptions: ChartView.SeriesAnimations
                            margins.top: 20
                            margins.bottom: 0
                            margins.left: 0
                            margins.right: 0

                            PieSeries {
                                id: libraryPie
                                holeSize: 0.45
                                size: 0.75
                                // Pop the hovered slice out slightly.
                                onHovered: (slice, state) => {
                                    slice.explodeDistanceFactor = 0.08;
                                    slice.exploded = state;
                                }
                            }
                        }

                        // Empty state
                        Text {
                            visible: statsProvider.totalBooks === 0
                            text: Theme.tr("No books in library yet")
                            color: Theme.textSecondary
                            font.italic: true
                            Layout.alignment: Qt.AlignHCenter
                        }
                    }
                }

                // ── Right panel: Rating + Top Genre ──
                Rectangle {
                    Layout.preferredWidth: 280
                    Layout.fillHeight: true
                    radius: Theme.radiusCard
                    color: Theme.surface

                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: Theme.cardPadding
                        spacing: Theme.spacingLarge

                        // Avg Rating
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: Theme.spacingSmall

                            Text {
                                text: Theme.tr("Average Rating")
                                color: Theme.textSecondary
                                font.pixelSize: Theme.fontSizeMedium
                                font.bold: true
                            }

                            Text {
                                text: statsProvider.averageRating > 0
                                      ? statsProvider.averageRating.toFixed(1) + " / 6"
                                      : "\u2014"
                                color: Theme.statusPlanned
                                font.pixelSize: 42
                                font.bold: true
                            }

                            // Star row
                            Row {
                                spacing: 4
                                Repeater {
                                    model: 6
                                    Text {
                                        text: (index + 1) <= Math.round(statsProvider.averageRating)
                                              ? "\u2605" : "\u2606"
                                        color: (index + 1) <= Math.round(statsProvider.averageRating)
                                               ? Theme.statusPlanned : Theme.textSecondary
                                        font.pixelSize: 22
                                    }
                                }
                            }
                        }

                        // Divider
                        Rectangle { Layout.fillWidth: true; height: 1; color: Theme.divider }

                        // Top Genre
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: Theme.spacingSmall

                            Text {
                                text: Theme.tr("Top Genre")
                                color: Theme.textSecondary
                                font.pixelSize: Theme.fontSizeMedium
                                font.bold: true
                            }

                            Text {
                                Layout.fillWidth: true
                                wrapMode: Text.WordWrap
                                text: Stats.leadingGenres(statsPage.genres) || "\u2014"
                                color: Theme.primary
                                font.pixelSize: Theme.fontSizeLarge
                                font.bold: true
                            }

                            Text {
                                visible: statsPage.genres.length > 0
                                text: visible ? statsPage.genres[0].count + " " + Theme.tr("books") : ""
                                color: Theme.textSecondary
                                font.pixelSize: Theme.fontSizeMedium
                            }
                        }

                        Item { Layout.fillHeight: true }
                    }
                }
            }

            // ═══════════════════════════════════
            // Section 3: Monthly Comparison Chart
            // ═══════════════════════════════════
            Rectangle {
                Layout.fillWidth: true
                Layout.leftMargin: Theme.pageMargin
                Layout.rightMargin: Theme.pageMargin
                Layout.preferredHeight: 400
                radius: Theme.radiusCard
                color: Theme.surface

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: Theme.cardPadding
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

            // ═══════════════════════════════════
            // Section 4: Yearly Stats Table
            // ═══════════════════════════════════
            Rectangle {
                Layout.fillWidth: true
                Layout.leftMargin: Theme.pageMargin
                Layout.rightMargin: Theme.pageMargin
                implicitHeight: yearlyColumn.implicitHeight + Theme.cardPadding * 2
                radius: Theme.radiusCard
                color: Theme.surface

                ColumnLayout {
                    id: yearlyColumn
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: Theme.cardPadding
                    spacing: Theme.spacingMedium

                    Text {
                        text: Theme.tr("Yearly Reading Stats")
                        color: Theme.textSecondary
                        font.pixelSize: Theme.fontSizeMedium
                        font.bold: true
                    }

                    // Header row
                    Row {
                        Layout.fillWidth: true

                        Text {
                            width: parent.width * 0.12
                            text: Theme.tr("Year")
                            color: Theme.textSecondary
                            font.pixelSize: Theme.fontSizeSmall
                            font.bold: true
                        }
                        Text {
                            width: parent.width * 0.15
                            text: Theme.tr("Books")
                            color: Theme.textSecondary
                            font.pixelSize: Theme.fontSizeSmall
                            font.bold: true
                            horizontalAlignment: Text.AlignHCenter
                        }
                        Text {
                            width: parent.width * 0.25
                            text: Theme.tr("Total Pages")
                            color: Theme.textSecondary
                            font.pixelSize: Theme.fontSizeSmall
                            font.bold: true
                            horizontalAlignment: Text.AlignHCenter
                        }
                        Text {
                            width: parent.width * 0.25
                            text: Theme.tr("Avg Pages")
                            color: Theme.textSecondary
                            font.pixelSize: Theme.fontSizeSmall
                            font.bold: true
                            horizontalAlignment: Text.AlignHCenter
                        }
                        Text {
                            width: parent.width * 0.23
                            text: Theme.tr("Avg Rating")
                            color: Theme.textSecondary
                            font.pixelSize: Theme.fontSizeSmall
                            font.bold: true
                            horizontalAlignment: Text.AlignHCenter
                        }
                    }

                    Rectangle { Layout.fillWidth: true; height: 1; color: Theme.divider }

                    // Data rows
                    Repeater {
                        model: statsProvider.booksPerYear

                        Row {
                            required property var modelData
                            required property int index
                            Layout.fillWidth: true

                            Text {
                                width: parent.width * 0.12
                                text: modelData.year
                                color: Theme.textOnSurface
                                font.pixelSize: Theme.fontSizeMedium
                                font.bold: true
                            }
                            Text {
                                width: parent.width * 0.15
                                text: modelData.count
                                color: Theme.primary
                                font.pixelSize: Theme.fontSizeMedium
                                font.bold: true
                                horizontalAlignment: Text.AlignHCenter
                            }
                            Text {
                                width: parent.width * 0.25
                                text: modelData.totalPages.toLocaleString()
                                color: Theme.textOnSurface
                                font.pixelSize: Theme.fontSizeMedium
                                horizontalAlignment: Text.AlignHCenter
                            }
                            Text {
                                width: parent.width * 0.25
                                text: modelData.avgPages
                                color: Theme.textOnSurface
                                font.pixelSize: Theme.fontSizeMedium
                                horizontalAlignment: Text.AlignHCenter
                            }
                            Text {
                                width: parent.width * 0.23
                                text: modelData.avgRating > 0
                                      ? modelData.avgRating.toFixed(1) + " \u2605"
                                      : "\u2014"
                                color: Theme.statusPlanned
                                font.pixelSize: Theme.fontSizeMedium
                                horizontalAlignment: Text.AlignHCenter
                            }
                        }
                    }

                    // Empty state
                    Text {
                        visible: statsProvider.booksPerYear.length === 0
                        text: Theme.tr("No yearly data yet")
                        color: Theme.textSecondary
                        font.italic: true
                        Layout.alignment: Qt.AlignHCenter
                        Layout.topMargin: Theme.spacingMedium
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.leftMargin: Theme.pageMargin
                Layout.rightMargin: Theme.pageMargin
                spacing: Theme.spacingMedium

                RankedBars {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.preferredWidth: 3
                    title: Theme.tr("Favourite authors")
                    emptyText: Theme.tr("No author with two finished books yet")
                    rows: statsProvider.topAuthors.map(a => ({
                        label: a.author, count: a.count,
                        note: a.avgRating > 0 ? a.avgRating.toFixed(1) + " \u2605" : ""
                    }))
                }

                RankedBars {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.preferredWidth: 2
                    title: Theme.tr("Ratings")
                    emptyText: Theme.tr("No ratings yet")
                    accent: Theme.statusPlanned
                    labelWidth: 32
                    rows: statsProvider.ratingDistribution.map(r => ({
                        label: r.rating + " \u2605", count: r.count
                    }))
                }
            }

            // ═══════════════════════════════════
            // Section 5: Genre Distribution (bars / pie / treemap)
            // ═══════════════════════════════════
            Rectangle {
                Layout.fillWidth: true
                Layout.leftMargin: Theme.pageMargin
                Layout.rightMargin: Theme.pageMargin
                implicitHeight: genreColumn.implicitHeight + Theme.cardPadding * 2
                radius: Theme.radiusCard
                color: Theme.surface

                ColumnLayout {
                    id: genreColumn
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: Theme.cardPadding
                    spacing: Theme.spacingMedium

                    // Header: title + chart-type switcher
                    RowLayout {
                        Layout.fillWidth: true
                        Layout.bottomMargin: 2
                        spacing: Theme.spacingMedium

                        Text {
                            Layout.fillWidth: true
                            text: Theme.tr("Genre Distribution")
                            color: Theme.textSecondary
                            font.pixelSize: Theme.fontSizeMedium
                            font.bold: true
                        }

                        Repeater {
                            model: [
                                { key: "Bars",    value: "bars" },
                                { key: "Pie",     value: "pie" },
                                { key: "Treemap", value: "treemap" }
                            ]

                            Rectangle {
                                required property var modelData
                                readonly property bool isSelected:
                                    statsPage.genreChartMode === modelData.value

                                width: modeText.implicitWidth + Theme.spacingLarge
                                height: 28
                                radius: 14
                                color: isSelected ? Theme.primary : Theme.surfaceVariant
                                border.width: 1
                                border.color: isSelected ? "transparent" : Theme.divider

                                Text {
                                    id: modeText
                                    anchors.centerIn: parent
                                    text: Theme.tr(parent.modelData.key)
                                    color: parent.isSelected ? Theme.textOnPrimary : Theme.textSecondary
                                    font.pixelSize: Theme.fontSizeSmall
                                    font.bold: parent.isSelected
                                }

                                MouseArea {
                                    anchors.fill: parent
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: statsPage.genreChartMode = parent.modelData.value
                                }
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
                                    Layout.preferredWidth: 120
                                    text: modelData.genre
                                    color: Theme.textSecondary
                                    font.pixelSize: Theme.fontSizeSmall
                                    elide: Text.ElideRight
                                    horizontalAlignment: Text.AlignRight
                                }

                                Rectangle {
                                    Layout.fillWidth: true
                                    height: 24
                                    radius: 4
                                    color: Theme.surfaceVariant

                                    Rectangle {
                                        id: genreBarFill
                                        readonly property color baseColor: statsPage.chartColors[index % statsPage.chartColors.length]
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

    // ── Inline component: Stat Card ──
    component StatCard: Rectangle {
        id: statCard
        property var value: 0
        property string label: ""
        property color accent: Theme.primary

        implicitHeight: 90
        radius: Theme.radiusCard
        color: cardHover.containsMouse ? Theme.surfaceVariant : Theme.surface
        // Gentle lift + accent outline on hover.
        scale: cardHover.containsMouse ? 1.03 : 1.0
        border.width: 1
        border.color: cardHover.containsMouse ? accent : Theme.outline

        Behavior on scale { NumberAnimation { duration: Theme.durationFast; easing.type: Theme.easeOut } }
        Behavior on color { ColorAnimation { duration: Theme.durationFast } }
        Behavior on border.color { ColorAnimation { duration: Theme.durationFast } }

        ColumnLayout {
            anchors.centerIn: parent
            spacing: Theme.spacingSmall

            Text {
                Layout.alignment: Qt.AlignHCenter
                text: String(statCard.value)
                color: statCard.accent
                font.pixelSize: 30
                font.bold: true
            }

            Text {
                Layout.alignment: Qt.AlignHCenter
                text: statCard.label
                color: Theme.textSecondary
                font.pixelSize: Theme.fontSizeSmall
            }
        }

        MouseArea {
            id: cardHover
            anchors.fill: parent
            hoverEnabled: true
        }
    }
}
