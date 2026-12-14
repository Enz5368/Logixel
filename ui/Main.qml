import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs
import Logixel 1.0

ApplicationWindow {
    id: win
    width: 1240; height: 780; minimumWidth: 850; minimumHeight: 610
    visible: true; title: "Logixel · Montage"
    color: "#101316"
    readonly property color ink: "#edf0f2"
    readonly property color soft: "#a4afb8"
    readonly property color mint: "#8ce4c5"
    font.family: "Segoe UI"
    function tc(frame) {
        const f=Math.max(0,frame), pad=n=>String(n).padStart(2,"0")
        return pad(Math.floor(f/108000))+":"+pad(Math.floor(f/1800)%60)+":"+pad(Math.floor(f/30)%60)+":"+pad(f%30)
    }
    component Txt: Text { color: win.ink; font.pixelSize: 14; elide: Text.ElideRight }
    component Cap: Txt { color: win.soft; font.pixelSize: 11; font.weight: Font.DemiBold; font.letterSpacing: 1.4 }
    component Card: Rectangle { radius: 8; color: "#1b2024"; border.color: "#30363b" }
    component Action: Button {
        id: b
        property bool accent: false
        implicitHeight: 36; implicitWidth: Math.max(72, label.implicitWidth+26)
        opacity: enabled ? 1 : 0.4
        background: Rectangle {radius: 5; color: b.accent ? (b.hovered?"#acedd7":win.mint) : (b.hovered?"#3b454d":"#2b3339")}
        contentItem: Txt { id: label; text: b.text; color: b.accent?"#10291f":win.ink
            horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter; font.weight: Font.DemiBold }
    }
    FileDialog {id: pick; title: "Importer un rush"; nameFilters: ["Vidéos (*.mov *.mp4 *.m4v *.mkv *.webm *.avi)", "Tous les fichiers (*)"]; onAccepted: ed.open(selectedFile)}
    FileDialog {id: save; title: "Exporter la sélection"; fileMode: FileDialog.SaveFile; defaultSuffix: "mp4"; nameFilters: ["Vidéo MP4 (*.mp4)"]; onAccepted: ed.render(selectedFile)}
    Shortcut {sequence: "Ctrl+O"; enabled: !ed.busy; onActivated: pick.open()}
    Shortcut {sequence: "Space"; onActivated: ed.toggle()}
    Shortcut {sequence: "I"; onActivated: ed.mark(true)}
    Shortcut {sequence: "O"; onActivated: ed.mark(false)}
    Shortcut {sequence: "Left"; onActivated: ed.seek(ed.cursor-1)}
    Shortcut {sequence: "Right"; onActivated: ed.seek(ed.cursor+1)}
    DropArea {anchors.fill: parent; onDropped: drop=>{if(drop.hasUrls) ed.open(drop.urls[0])}}
    ColumnLayout {
        anchors.fill: parent; anchors.margins: 14; spacing: 10
        RowLayout {
            Layout.fillWidth: true; Layout.preferredHeight: 44; spacing: 10
            Rectangle {width: 32; height: 32; radius: 8; color: win.mint
                Text {anchors.centerIn: parent; text: "L"; color: "#113326"; font.pixelSize: 22; font.bold: true}}
            Txt {text: "Logixel"; font.pixelSize: 23; font.weight: Font.DemiBold}
            Rectangle {Layout.leftMargin: 7; width: 1; height: 22; color: "#42494e"}
            Txt {text: "Montage"; color: win.soft}
            Item {Layout.fillWidth: true}
            Action {text: ed.preparing?"Annuler l’import":ed.busy?"Annuler l’export":"Exporter en MP4"; accent: true; enabled: ed.count>0 || ed.busy; onClicked: ed.busy?ed.cancel():save.open()}
        }
        RowLayout {
            Layout.fillWidth: true; Layout.fillHeight: true; spacing: 8
            Card {Layout.preferredWidth: Math.min(244,win.width*0.19); Layout.fillHeight: true
                ColumnLayout {anchors.fill: parent; anchors.margins: 16; spacing: 14
                    Cap {text: "MÉDIAS"}
                    Action {text: "+   Importer"; enabled: !ed.busy; Layout.fillWidth: true; onClicked: pick.open()}
                    Rectangle {Layout.fillWidth: true; height: 1; color: "#333b41"}
                    Txt {text: ed.count?ed.name:"Aucun rush importé"; Layout.fillWidth: true; wrapMode: Text.WrapAnywhere; color: ed.count?win.ink:win.soft}
                    Txt {text: ed.count?win.tc(ed.count):"Déposez un fichier vidéo ici."; Layout.fillWidth: true; wrapMode: Text.WordWrap; color: win.soft; font.pixelSize: 12}
                    Item {Layout.fillHeight: true}
                }
            }
            Card {Layout.fillWidth: true; Layout.fillHeight: true
                ColumnLayout {anchors.fill: parent; anchors.margins: 12; spacing: 8
                    Cap {text: "MONITEUR"}
                    Rectangle {Layout.fillWidth: true; Layout.fillHeight: true; color: "#0c0e10"; radius: 4; clip: true
                        Preview {id: ed; objectName: "editor"; anchors.fill: parent}
                        Column {visible: !ed.count; anchors.centerIn: parent; spacing: 8
                            Txt {anchors.horizontalCenter: parent.horizontalCenter; text: ed.preparing?"Préparation de la vidéo":"Votre premier montage"; font.pixelSize: 20}
                            Txt {anchors.horizontalCenter: parent.horizontalCenter; text: ed.preparing?"Conversion HDR vers SDR":"Importez une vidéo pour commencer."; color: win.soft}
                        }
                    }
                    RowLayout {Layout.fillWidth: true
                        Action {text: ed.playing?"Pause":"Lecture"; enabled: ed.count>0; onClicked: ed.toggle()}
                        Item {Layout.fillWidth: true}
                        Txt {text: win.tc(ed.cursor); font.family: "Consolas"; color: win.mint}
                    }
                }
            }
            Card {Layout.preferredWidth: Math.min(230,win.width*0.19); Layout.fillHeight: true
                ColumnLayout {anchors.fill: parent; anchors.margins: 16; spacing: 12
                    Cap {text: "INSPECTEUR"}
                    Txt {text: "Source"; font.weight: Font.DemiBold}
                    Txt {text: ed.description||"—"; color: win.soft; Layout.fillWidth: true; wrapMode: Text.Wrap}
                    Rectangle {Layout.fillWidth: true; height: 1; color: "#333b41"}
                    Txt {text: "Export"; font.weight: Font.DemiBold}
                    Txt {text: "MP4 · H.264 / AAC\n1080p · 30 i/s"; color: win.soft; lineHeight: 1.3}
                    Item {Layout.fillHeight: true}
                }
            }
        }
        Card {Layout.fillWidth: true; Layout.preferredHeight: 190
            ColumnLayout {anchors.fill: parent; anchors.margins: 14; spacing: 7
                RowLayout {Layout.fillWidth: true; Cap {text:"TIMELINE"} Item {Layout.fillWidth:true}
                    Action {text:"Entrée  [I]"; enabled: ed.count>0 && !ed.busy; onClicked: ed.mark(true)}
                    Action {text:"Sortie  [O]"; enabled: ed.count>0 && !ed.busy; onClicked: ed.mark(false)}
                }
                Item {
                    id: ruler
                    Layout.fillWidth: true; Layout.preferredHeight: 24
                    readonly property int divisions: Math.max(2, Math.floor(width / 130))
                    Repeater {
                        model: ruler.divisions*5 + 1
                        delegate: Rectangle {
                            required property int index
                            x: (ruler.width-1)*index/(5*ruler.divisions)
                            width: 1; height: index%5===0 ? 8 : 4
                            anchors.bottom: parent.bottom; color: "#66737c"
                            Txt {
                                visible: index%5===0 && index<5*ruler.divisions && ed.count>0
                                anchors.bottom: parent.top
                                text: win.tc(Math.round(ed.count*index/(ruler.divisions*5)))
                                font.family: "Consolas"; font.pixelSize: 11; color: win.soft
                            }
                        }
                    }
                }
                Rectangle {id: track; Layout.fillWidth:true; Layout.fillHeight:true; color:"#14191c"; radius:4; clip:true
                    Rectangle {visible: ed.count>0; x:track.width*ed.first/Math.max(1,ed.count); width:track.width*(ed.limit-ed.first)/Math.max(1,ed.count); height:parent.height; color:"#294b44"; border.color:win.mint; radius:4}
                    Txt {anchors.centerIn:parent; text:ed.count?ed.name:"Piste vidéo"; color:ed.count?win.ink:win.soft}
                    Rectangle {visible: ed.count>0; x:(track.width-2)*ed.cursor/Math.max(1,ed.count-1); width:2; height:parent.height; color:"#fff"}
                    MouseArea {anchors.fill:parent; function scrub(x){ed.seek(Math.round(x/width*(ed.count-1)))} onPressed: mouse=>scrub(mouse.x); onPositionChanged: mouse=>{if(pressed) scrub(mouse.x)}}
                }
                RowLayout {Layout.fillWidth:true
                    Txt {text:win.tc(ed.first)+"   →   "+win.tc(ed.limit); color:win.soft; font.family:"Consolas"; font.pixelSize:12}
                    Item {Layout.fillWidth:true}
                    Txt {text:"Durée   "+win.tc(ed.limit-ed.first); font.pixelSize:12}
                }
            }
        }
        Txt {text:ed.status||"Prêt"; Layout.fillWidth:true; color:win.soft; font.pixelSize:12; wrapMode:Text.WrapAnywhere}
    }
}
