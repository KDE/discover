import QtQuick

DiscoverTest {
    Component {
        id: transactionComponent
        QtObject {
            property int cancellations: 0
            function cancel() { ++cancellations }
        }
    }

    function test_transactionDestroyed() {
        const transaction = transactionComponent.createObject(appRoot)
        const dialog = appRoot.showProceedDialog(transaction, "Confirm changes", "Remove a package?")
        verify(dialog.visible)
        transaction.destroy()
        verify(waitForSignal(dialog, "closed"), "The dialog should close when its transaction is destroyed")
    }

    function test_dismiss() {
        const transaction = transactionComponent.createObject(appRoot)
        const dialog = appRoot.showProceedDialog(transaction, "Confirm changes", "Remove a package?")
        dialog.close()
        if (dialog.visible) {
            verify(waitForSignal(dialog, "closed"))
        }
        compare(transaction.cancellations, 1)
        transaction.destroy()
    }
}
