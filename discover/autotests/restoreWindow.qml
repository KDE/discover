import QtQuick
import QtTest

DiscoverTest {
    function test_restoreShowsHiddenWindow() {
        appRoot.hide()
        verify(!appRoot.visible, "main window is hidden")
        app.restore()
        verify(appRoot.visible, "restore() shows the main window")
    }
}
