import QtQuick 2.0
import QtTest 1.1

DiscoverTest
{
    function test_open() {
        verify(appRoot.pageStack.currentItem, "has a page");
        while (appRoot.pageStack.currentItem.title === "Loading…")
            waitForRendering();
        compare(appRoot.pageStack.currentItem.application.packageName, "CMakeLists.txt", "pkgname");
    }
}
