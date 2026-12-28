import QtQml

QtObject {
    property string text
    property bool enabled: true
    property bool checkable
    property bool checked
    property var shortcut
    signal triggered()
}
