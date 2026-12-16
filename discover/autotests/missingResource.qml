import QtQuick 2.0
import QtTest 1.1

DiscoverTest
{
    function test_open() {
        while (appRoot.pageStack.currentItem.title === "Loading…")
            verify(waitForSignal(appRoot.pageStack, "currentItemChanged"), "error page opened");
        compare(appRoot.pageStack.currentItem.title, "Error")
    }
}
