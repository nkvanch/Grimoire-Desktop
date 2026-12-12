import QtQuick
import QtQuick.Layouts
import Grimoire

// The picture of the record being made in the homebrew builder (photos plan).
PictureField {
    objectName: "pictureField"
    // what it uses from the page it sits in
    property var homebrew
    property var page
    Layout.fillWidth: true
    source: homebrew
    iconUri: page.draft.imageUri || ""
    recordName: page.draft.name || ""
    problem: page.imageProblem
    onFailed: error => page.imageProblem = error
    onPicked: (icon, detail) => { page.imageProblem = ""; page.setField("imageUri", icon); page.setField("imageDetailUri", detail) }
    onRemoved: { page.imageProblem = ""; page.setField("imageUri", ""); page.setField("imageDetailUri", "") }
}
