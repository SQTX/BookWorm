import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import BookWorm
import "../logic/bookform.js" as Form
import "../logic/bookpage.js" as BookPage

// Sets up a challenge, or changes one: what to count, how much, until when.
Dialog {
    id: dialog

    // The challenge being changed; null when setting up a new one.
    property var original: null
    property string metric: "books"
    // The deadline is either a period from today or a date.
    property bool byPeriod: true

    property string today: ""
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
    // Only an existing challenge has a start to change; a new one starts today.
    readonly property string start: original ? Form.toIso(startField.text) || "" : today
    // An existing one may lie in the past: the books finished then still count.
    readonly property bool dateValid: start !== "" && deadline !== "" && deadline >= start
    readonly property bool valid: nameField.text.trim() !== "" && !nameField.tooLong && Form.toNumber(targetField.text) > 0
                                  && dateValid

    // Why the last attempt to save failed, as a translation key.
    property string _failure: ""

    signal saved()

    objectName: "challengeForm"
    modal: true
    anchors.centerIn: Overlay.overlay
    width: 520
    padding: Theme.spacingXL
    standardButtons: Dialog.NoButton
    closePolicy: Dialog.NoAutoClose
    header: null
    footer: null

    background: Panel { elevated: true }

    function openNew() {
        original = null;
        open();
    }
    function openFor(challenge) {
        original = challenge;
        open();
    }

    onAboutToShow: {
        _failure = "";
        today = Qt.formatDate(new Date(), "yyyy-MM-dd");
        nameField.text = original ? original.name : "";
        metric = original ? original.metric : "books";
        targetField.text = original ? original.targetValue : "5";
        // A period would count from today, not from the start of the challenge.
        byPeriod = !original;
        countField.text = "3";
        unitSelect.value = "month";
        startField.text = original ? Form.toDisplay(original.createdAt) : "";
        dateField.text = original ? Form.toDisplay(original.deadline) : "";
    }
    onOpened: nameField.forceActiveFocus()

    contentItem: ColumnLayout {
        spacing: 14

        Text {
            text: dialog.original ? Theme.tr("Edit challenge") : Theme.tr("New Challenge")
            color: Theme.textOnSurface
            font.pixelSize: Theme.fontSizeTitle
            font.bold: true
        }

        FormField {
            label: Theme.tr("Challenge name")
            FormInput {
                id: nameField
                objectName: "name"
                limit: 256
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
            visible: !dialog.original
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
                visible: dialog.original !== null
                label: Theme.tr("From")
                FormInput {
                    id: startField
                    objectName: "start"
                    placeholderText: "DD-MM-YYYY"
                    maximumLength: 10
                    validator: RegularExpressionValidator { regularExpression: /[0-9.\/\-]*/ }
                    valid: activeFocus || dialog.start !== ""
                }
            }
            FormField {
                visible: !dialog.byPeriod
                label: dialog.original ? Theme.tr("To") : Theme.tr("End date")
                FormInput {
                    id: dateField
                    objectName: "date"
                    placeholderText: "DD-MM-YYYY"
                    maximumLength: 10
                    validator: RegularExpressionValidator { regularExpression: /[0-9.\/\-]*/ }
                    valid: activeFocus || text === "" || dialog.dateValid
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.topMargin: Theme.spacingMedium
            spacing: Theme.spacingMedium

            Text {
                objectName: "status"
                Layout.fillWidth: true
                text: nameField.tooLong ? Theme.tr("The challenge name is too long (up to 256 characters)")
                    : dialog.deadline === "" || dialog.start === "" ? ""
                    : !dialog.dateValid ? (dialog.original ? Theme.tr("The end is before the start")
                                                           : Theme.tr("This date has already passed"))
                    : dialog._failure !== "" ? Theme.tr(dialog._failure)
                    : dialog.original ? Theme.tr("Length") + ": " + Theme.days(BookPage.daysBetween(dialog.start, dialog.deadline))
                    : Theme.tr("Deadline:") + " " + Form.toDisplay(dialog.deadline)
                color: nameField.tooLong || dialog._failure !== "" || (dialog.start !== "" && dialog.deadline !== "" && !dialog.dateValid)
                       ? Theme.error : Theme.textSecondary
                font.pixelSize: Theme.fontSizeMedium
                wrapMode: Text.WordWrap
                maximumLineCount: 2
                elide: Text.ElideRight
            }
            AppButton {
                variant: "ghost"
                text: Theme.tr("Cancel")
                onClicked: dialog.reject()
            }
            AppButton {
                objectName: "create"
                text: dialog.original ? Theme.tr("Save") : Theme.tr("Create")
                enabledState: dialog.valid
                onClicked: {
                    var name = nameField.text.trim();
                    var target = Form.toNumber(targetField.text);
                    dialog._failure = dialog.original
                        ? bookController.updateChallenge(dialog.original.id, name, dialog.metric, target,
                                                         dialog.start, dialog.deadline)
                        : bookController.addChallenge(name, dialog.metric, target,
                        dialog.byPeriod ? "" : dialog.deadline,
                        dialog.byPeriod ? unitSelect.value : "custom",
                        dialog.byPeriod ? Form.toNumber(countField.text) : 0);
                    if (dialog._failure === "") {
                        dialog.saved();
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
