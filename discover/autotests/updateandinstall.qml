import QtQuick 2.0
import org.kde.discover.app 1.0
import QtTest 1.1

DiscoverTest
{
    function test_openResource() {
        app.openMode("Update");

        {// we start an update
            var updatePage = appRoot.pageStack.currentItem;
            compare(typeName(updatePage), "UpdatesPage")
            if (updatePage.state === "fetching")
                verify(waitForSignal(updatePage, "stateChanged"), "fetching finished")
            compare(updatePage.state, "has-updates", "to update")
            var action = updatePage.actions[0]
            verify(action);
            action.trigger();
            compare(updatePage.state, "progressing", "updating")
        }

        {//we start installing a resource
            app.openApplication("dummy://dummy.1");
            verify(waitForSignal(appRoot.pageStack, "currentItemChanged"))

            var button = findChild(appRoot.pageStack.currentItem, "InstallApplicationButton")
            console.log("button", appRoot.pageStack.currentItem, button)
            verify(button)
            verify(!button.isActive)
            button.click()
        }

        app.openMode("Update");
        {
            var updatePage = appRoot.pageStack.currentItem;
            compare(typeName(updatePage), "UpdatesPage")
            while(updatePage.state === "fetching" || updatePage.state === "progressing") {
                waitForSignal(updatePage, "stateChanged")
            }
            compare(updatePage.state, "now-uptodate", "to update")
        }
    }
}
