import QtQuick 2.0
import QtTest 1.1

DiscoverTest
{
    function test_open() {
        verify(appRoot.pageStack.currentItem, "has a loading page");
        while (!isType(appRoot.pageStack.currentItem, "ApplicationPage"))
            verify(waitForSignal(appRoot.pageStack, "currentItemChanged"), "application page opened");
        compare(appRoot.pageStack.currentItem.application.name, "techie1", "same application");
        compare(appRoot.pageStack.currentItem.application.packageName, "techie1", "pkgname");
    }
}
