import QtQuick
import QtTest

DiscoverTest {
    function test_openCategory() {
        verify(appRoot.pageStack.currentItem, "has a page");
        while (appRoot.pageStack.currentItem.name === "")
            verify(waitForRendering());
        compare(appRoot.pageStack.currentItem.name, "dummy 2.1", "same category");
    }
}
