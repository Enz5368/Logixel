import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Dialog {
    id: guard
    required property var prefs
    required property bool waves
    required property bool focusedWindow
    required property int revision
    property string kind
    property var operation: null
    property bool keyboard:false
    property int duration:600
    property bool holding: countdown.running
    property real fraction:0
    modal:true
    anchors.centerIn:parent
    width:Math.min(410,parent.width-30)
    closePolicy:Popup.CloseOnEscape | Popup.CloseOnPressOutside
    function request(label,type,callback,key=false) {
        if (visible || operation || !focusedWindow) return
        title=label
        kind=type
        duration=Math.max(300,Math.min(5000,prefs[type]))
        operation=callback
        keyboard=key && !prefs.confirm
        open()
        button.forceActiveFocus()
        if (keyboard) begin()
    }
    function begin() {
        if (!operation || prefs.confirm || holding || !focusedWindow) return
        fraction=0
        countdown.restart()
        fill.restart()
    }
    function abort() {
        countdown.stop()
        fill.stop()
        fraction=0
        keyboard=false
    }
    function execute() {
        const run=operation
        operation=null
        abort()
        close()
        if (run && focusedWindow) run()
    }
    onAboutToHide:{abort();operation=null;classic.close()}
    onClosed:abort()
    onRevisionChanged:if (visible) close()
    onFocusedWindowChanged:if (!focusedWindow && visible) close()
    Timer {id:countdown;interval:guard.duration;onTriggered:guard.execute()}
    NumberAnimation {id:fill;target:guard;property:"fraction";from:0;to:1;duration:guard.duration}
    ColumnLayout {
        width:parent.width
        Button {
            id:button
            objectName:"confirmHold"
            Layout.fillWidth:true
            implicitHeight:46
            text: guard.prefs.confirm?"Confirmer":guard.holding?
                  "Maintenir · "+((1-guard.fraction)*guard.duration/1000).toFixed(1)+" s":
                  "Maintenir pour confirmer"
            background: Rectangle {
                radius:6;color:"#40262b";border.color:"#c76d70"
                Liquid {anchors.fill:parent;visible:guard.holding;fraction:guard.fraction;tint:"#a24956";animate:guard.waves}
            }
            onPressed:if (!guard.keyboard) guard.begin()
            onPressedChanged:if (!pressed && !guard.keyboard) guard.abort()
            onClicked:if (guard.prefs.confirm) guard.execute()
            onCanceled:guard.abort()
            Keys.onPressed:e=>{
                if (e.key===Qt.Key_Delete) e.accepted=true
                if (e.key===Qt.Key_Escape) {guard.close();e.accepted=true}
            }
            Keys.onReleased:e=>{
                if (e.key===Qt.Key_Delete && !e.isAutoRepeat && guard.keyboard) guard.close()
            }
        }
        RowLayout {
            Button {text:"Retour";onClicked:guard.close()}
            Item {Layout.fillWidth:true}
            Button {
                visible:!guard.prefs.confirm
                text:"Confirmation classique…"
                onClicked:{guard.abort();classic.open()}
            }
        }
    }
    Dialog {
        id:classic
        anchors.centerIn:parent
        title:guard.title;modal:true
        footer:DialogButtonBox {
            Button {text:"Confirmer";DialogButtonBox.buttonRole:DialogButtonBox.AcceptRole}
            Button {text:"Retour";DialogButtonBox.buttonRole:DialogButtonBox.RejectRole}
        }
        onAccepted:guard.execute()
        onRejected:guard.close()
    }
}
