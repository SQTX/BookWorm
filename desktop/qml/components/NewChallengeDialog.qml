import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import BookWorm
import "../logic/bookform.js" as Form

// Sets up a challenge: what to count, how much of it, and until when.
Dialog {
    id: dialog

    property string metric: "books"
    // The deadline is either a period from today or a date.
    property bool byPeriod: true

    readonly property string today: Qt.formatDate(new Date(), "yyyy-MM-dd")
    readonly property string deadline: {
        if (!byPeriod)
            return Form.toIso(dateField.text) || "";
        var count = Form.toNumber(countField.text);
        if (count < 1)
            return "";
        var d = new Date();
        if (unitSelect.value === "day")
            d.setDate(d.getDate() + count);
        else if (unitSelect.value === "month")
            d.setMonth(d.getMonth() + count);
        else
            d.setFullYear(d.getFullYear() + count);
        return Qt.formatDate(d, "yyyy-MM-dd");
    }
    readonly property bool valid: nameField.text.trim() !== "" && Form.toNumber(targetField.text) > 0
                                  && deadline !== "" && deadline >= today

    signal created()

    objectName: "newChallenge"
    modal: true
    anchors.centerIn: Overlay.overlay
    width: 520
    padding: Theme.spacingXL
    standardButtons: Dialog.NoButton
    closePolicy: Dialog.NoAutoClose
    header: null
    footer: null

    background: Panel { elevated: true }

    onAboutToShow: {
        nameField.text = "";
        metric = "books";
        targetField.text = "5";
        byPeriod = true;
        countField.text = "3";
        unitSelect.value = "month";
        dateField.text = "";
    }
    onOpened: nameField.forceActiveFocus()

    contentItem: ColumnLayout {
        spacing: 14

        Text {
            text: Theme.tr("New Challenge")
            color: Theme.textOnSurface
            font.pixelSize: Theme.fontSizeTitle
            font.bold: true
        }

        FormField {
            label: Theme.tr("Challenge name")
            FormInput {
                id: nameField
                objectName: "name"
                placeholderText: Theme.tr("e.g. Summer Reading")
            }
        }

        FormField {
            label: Theme.tr("What counts")
            Choices {
                name: "metric"
                current: dialog.metric
                options: [
                    { value: "books",         label: Theme.tr("Books read") },
                    { value: "pages",         label: Theme.tr("Pages read") },
                    { value: "pages_per_day", label: Theme.tr("Pages per day") }
                ]
                onPicked: value => dialog.metric = value
            }
        }

        FormField {
            label: Theme.tr("Timeframe")
            Choices {
                name: "mode"
                current: dialog.byPeriod ? "period" : "date"
                options: [
                    { value: "period", label: Theme.tr("Period") },
                    { value: "date",   label: Theme.tr("End date") }
                ]
                onPicked: value => dialog.byPeriod = value === "period"
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.spacingLarge
            uniformCellSizes: true

            FormField {
                label: dialog.metric === "books" ? Theme.tr("Number of books")
                     : dialog.metric === "pages" ? Theme.tr("Number of pages") : Theme.tr("Pages per day")
                FormInput {
                    id: targetField
                    objectName: "target"
                    validator: IntValidator { bottom: 0; top: 1000000 }
                }
            }
            FormField {
                visible: dialog.byPeriod
                label: Theme.tr("For how long")
                FormInput {
                    id: countField
                    objectName: "count"
                    validator: IntValidator { bottom: 0; top: 999 }
                }
            }
            FormField {
                visible: dialog.byPeriod
                label: Theme.tr("Unit")
                FormSelect {
                    id: unitSelect
                    objectName: "unit"
                    options: [
                        { value: "day",   label: Theme.tr("Days") },
                        { value: "month", label: Theme.tr("Months") },
                        { value: "year",  label: Theme.tr("Years") }
                    ]
                }
            }
            FormField {
                visible: !dialog.byPeriod
                label: Theme.tr("End date")
                FormInput {
                    id: dateField
                    objectName: "date"
                    placeholderText: "DD-MM-YYYY"
                    maximumLength: 10
                    validator: RegularExpressionValidator { regularExpression: /[0-9.\/\-]*/ }
                    valid: activeFocus || text === "" || dialog.deadline >= dialog.today
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.topMargin: Theme.spacingMedium
            spacing: Theme.spacingMedium

            Text {
                Layout.fillWidth: true
                text: dialog.deadline === "" ? ""
                    : dialog.deadline < dialog.today ? Theme.tr("This date has already passed")
                    : Theme.tr("Deadline:") + " " + Form.toDisplay(dialog.deadline)
                color: dialog.deadline < dialog.today ? Theme.error : Theme.textSecondary
                font.pixelSize: Theme.fontSizeMedium
                elide: Text.ElideRight
            }
            AppButton {
                variant: "ghost"
                text: Theme.tr("Cancel")
                onClicked: dialog.reject()
            }
            AppButton {
                objectName: "create"
                text: Theme.tr("Create")
                enabledState: dialog.valid
                onClicked: {
                    var ok = bookController.addChallenge(
                        nameField.text.trim(), dialog.metric, Form.toNumber(targetField.text),
                        dialog.byPeriod ? "" : dialog.deadline,
                        dialog.byPeriod ? unitSelect.value : "custom",
                        dialog.byPeriod ? Form.toNumber(countField.text) : 0);
                    if (ok) {
                        dialog.created();
                        dialog.close();
                    }
                }
            }
        }
    }

    component Choices: RowLayout {
        id: choices
        property string name
        property var options: []
        property string current
        signal picked(string value)

        Layout.fillWidth: true
        spacing: Theme.spacingMedium

        Repeater {
            model: choices.options

            Chip {
                required property var modelData
                objectName: choices.name + "-" + modelData.value
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                Layout.preferredHeight: 32
                text: modelData.label
                selected: choices.current === modelData.value
                onClicked: choices.picked(modelData.value)
            }
        }
    }
}
