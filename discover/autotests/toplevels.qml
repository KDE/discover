import QtQuick
import QtTest
import org.kde.discover as Discover

DiscoverTest {
    onReset: {
        appRoot.currentTopLevel = appRoot.topBrowsingComp
    }

    function test_openCategory() {
        var categoryName = "dummy 3";
        app.openCategory(categoryName);
        verify(appRoot.pageStack.currentItem, "has a page");
        compare(appRoot.pageStack.currentItem.name, categoryName, "same category");
        verify(waitForRendering())

        categoryName = "dummy 4";
        app.openCategory(categoryName);
        verify(appRoot.pageStack.currentItem, "has a page");
        compare(appRoot.pageStack.currentItem.name, categoryName, "same category");
        verify(waitForRendering())
    }

    function test_openHome() {
        var drawer = appRoot.globalDrawer;
        drawer.actions[0].children[2].trigger()
        compare(appRoot.pageStack.currentItem.name, "dummy 3", "same category");

        app.openMode("Browsing");

        compare(typeName(appRoot.pageStack.currentItem), "BrowsingPage", "home page");
        compare(drawer.currentSubMenu, null)
    }

    function test_navigateThenUpdate() {
        var drawer = appRoot.globalDrawer;
        var firstitem = drawer.actions[0].children[2]
        var updateButton;
        chooseChild(drawer, function(object) {
            if (object.objectName === "updateButton") {
                updateButton = object;
                return true
            }
            return false;
        });

        firstitem.trigger()
        verify(updateButton.enabled)
        updateButton.click()

        compare(appRoot.currentTopLevel, appRoot.topUpdateComp, "correct component, updates");
    }

    function test_update() {
        app.openMode("Update");

        var updatePage = appRoot.pageStack.currentItem;
        compare(typeName(updatePage), "UpdatesPage")
        if (updatePage.state === "fetching")
            verify(waitForSignal(updatePage, "stateChanged"), "fetching finished")
        compare(updatePage.state, "has-updates", "to update")
        var action = updatePage.actions[0]
        verify(action);
        action.trigger();
        compare(updatePage.state, "progressing", "updating")

        // Closing while updating only hides the window, Discover keeps running until done
        verify(appRoot.visible);
        verify(waitForRendering())
        appRoot.close()
        verify(!appRoot.visible, "window hidden while the update runs");
        compare(updatePage.state, "progressing", "still updating")

        // Bring it back, otherwise Discover quits as soon as the update is done
        app.restore()
        verify(appRoot.visible, "restore() shows the window again");

        while(updatePage.state !== "now-uptodate")
            waitForSignal(updatePage, "stateChanged")
        compare(Discover.ResourcesModel.updatesCount, 0, "should be up to date")
    }

    function test_search() {
        app.openMode("Browsing");
        app.openSearch("cocacola")
        while(!isType(appRoot.pageStack.currentItem, "ApplicationsListPage"))
            verify(waitForSignal(appRoot.pageStack, "currentItemChanged"))
        var listPage = appRoot.pageStack.currentItem
        while(listPage.count>0)
            verify(waitForSignal(listPage, "countChanged"))
        compare(listPage.count, 0)
        compare(listPage.search, "cocacola")
        app.openSearch("dummy")
        listPage = appRoot.pageStack.currentItem
        compare(listPage.search, "dummy")
//     compare(listPage.count, Discover.ResourcesModel.rowCount()/2)
    }

    function test_modes() {
        app.openMode("Browsing");
        compare(appRoot.currentTopLevel, appRoot.topBrowsingComp, "correct component, browsing");
        verify(waitForRendering())

        app.openMode("Installed");
        compare(appRoot.currentTopLevel, appRoot.topInstalledComp, "correct component, installed");
        verify(waitForRendering())

        app.openMode("Update");
        compare(appRoot.currentTopLevel, appRoot.topUpdateComp, "correct component, updates");
        verify(waitForRendering())

        app.openMode("Sources");
        compare(appRoot.currentTopLevel, appRoot.topSourcesComp, "correct component, sources");
        verify(waitForRendering())
    }
}
