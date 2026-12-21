import QtQuick
import QtTest

DiscoverTest {
    function test_restoreHeadlessDuringUpdate() {
        verify(!appRoot.visible, "headless instance starts hidden")

        const updatesPage = appRoot.leftPage
        compare(typeName(updatesPage), "UpdatesPage")
        if (updatesPage.startHeadlessUpdate)
            verify(waitForSignal(updatesPage, "startHeadlessUpdateChanged"), "headless update starts")
        verify(!updatesPage.startHeadlessUpdate, "headless update has started")
        compare(updatesPage.state, "progressing", "update is in progress")

        app.restore()
        verify(appRoot.visible, "restore() shows the window with the update in progress")
    }
}
