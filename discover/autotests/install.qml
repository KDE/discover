import QtQuick
import QtTest
import org.kde.discover as Discover

DiscoverTest {
    function test_openResource() {
        app.openApplication("dummy://dummy.1");
        verify(waitForSignal(appRoot.pageStack, "currentItemChanged"))
        verify(appRoot.pageStack.currentItem, "has a page");

        var button = findChild(appRoot.pageStack.currentItem, "InstallApplicationButton")
        verify(!button.isActive)
        button.click()
        verify(button.isActive)
        verify(waitForSignal(button, "isActiveChanged", 30000), "install transaction finishes")
        verify(!button.isActive)
    }

    SignalSpy {
        id: cancelSpy
        target: Discover.TransactionModel
        signalName: "transactionRemoved"
    }
    function test_cancel() {
        app.openApplication("dummy://dummy.2");
        verify(waitForSignal(appRoot.pageStack, "currentItemChanged"))
        var button = findChild(appRoot.pageStack.currentItem, "InstallApplicationButton")
        verify(!button.isActive)

        cancelSpy.clear()
        var state = button.application.state;

        button.click()
        verify(button.isActive)
        button.listener.cancel()
        verify(!button.isActive)
        compare(cancelSpy.count, 1)
        verify(state === button.application.state)
    }
}
