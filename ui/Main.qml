import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs
import Logixel 1.0

ApplicationWindow {
    id: win
    width: 1240; height: 780; minimumWidth: 850; minimumHeight: 610
    visible: true; title: "Logixel · Montage"
    color: "#151515"
    readonly property color ink: "#eeeeea"
    readonly property color soft: "#b9b9b5"
    readonly property color mint: "#dddcd8"
    font.family: "Segoe UI"
    property var importQueue: []
    property var chosen: []
    property real hoverFrame: -1
    readonly property int span: ed.baseFrames ? ed.count : Math.max(900,ed.count+150)
    function addChosen(frame) {
        for (const asset of chosen) {
            if (ed.placeSource(asset.url,frame)) frame += asset.frames
        }
    }
    property bool exportFull: true
    function importFiles(urls) {
        importQueue = importQueue.concat(Array.from(urls))
        nextImport()
    }
    function nextImport() {
        if (ed.busy || !importQueue.length) return
        const url = importQueue[0]
        importQueue = importQueue.slice(1)
        ed.importSource(url)
        if (!ed.busy) Qt.callLater(nextImport)
    }
    Connections {
        target: ed
        function onPrepared(ok) {
            Qt.callLater(win.nextImport)
        }
    }
    function tc(frame) {
        const f=Math.max(0,frame), pad=n=>String(n).padStart(2,"0")
        return pad(Math.floor(f/108000))+":"+pad(Math.floor(f/1800)%60)+":"+pad(Math.floor(f/30)%60)+":"+pad(f%30)
    }
    component Txt: Text { color: win.ink; font.pixelSize: 14; elide: Text.ElideRight }
    component Cap: Txt { color: win.soft; font.pixelSize: 11; font.weight: Font.DemiBold; font.letterSpacing: 0.3 }
    component Card: Rectangle { radius: 0; color: "#202020"; border.color: "#383838" }
    component Action: Button {
        id: b
        property bool accent: false
        implicitHeight: 36; implicitWidth: Math.max(72, label.implicitWidth+26)
        opacity: enabled ? 1 : 0.4
        background: Rectangle {radius: 0; border.color: b.accent ? "#dddcd8" : "#545454"; color: b.accent ? (b.hovered?"#ffffff":win.mint) : (b.hovered?"#343434":"#202020")}
        contentItem: Txt { id: label; text: b.text; color: b.accent?"#202020":win.ink
            horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter; font.weight: Font.DemiBold }
    }
    component ClipRows: ListView {
        id: rows
        required property bool visual
        model: visual ? ed.visualTracks : ed.audioTracks
        visible: count > 0
        Layout.fillWidth: true
        Layout.preferredHeight: Math.min(68, count*34)
        clip: true
        ScrollBar.vertical: ScrollBar {}
        delegate: Item {
            id: row
            required property var modelData
            required property int index
            width: rows.width; height: 34
            Rectangle {
                id: clipBox
                x: modelData.offset * row.width / Math.max(1,win.span)
                width: Math.max(3,modelData.frames * row.width / Math.max(1,win.span))
                height: 31; clip: true; radius: 3
                color: rows.visual ? "#494655" : "#304442"
                Image {
                    width: rows.visual ? Math.min(56,parent.width) : parent.width
                    height: parent.height
                    source: rows.visual ? modelData.thumb : modelData.wave
                    opacity: rows.visual ? 1 : 0.3
                    fillMode: rows.visual ? Image.PreserveAspectCrop : Image.Stretch
                }
                Txt {
                    anchors.fill: parent; anchors.leftMargin: rows.visual ? 60 : 8
                    verticalAlignment: Text.AlignVCenter
                    text: modelData.name
                }
                Rectangle {
                    visible: rows.visual && !!modelData.audio
                    anchors.bottom: parent.bottom; width: parent.width; height: 9
                    color: "#385650"; clip: true
                    Image {
                        x: rows.visual ? -row.width*modelData.in/Math.max(1,win.span) : 0
                        width: rows.visual ? row.width*modelData.sourceFrames/Math.max(1,win.span) : 0
                        height: parent.height; source: modelData.wave; fillMode: Image.Stretch
                    }
                }
                MouseArea {
                    anchors.fill: parent; enabled: !ed.busy
                    property real origin
                    property int initial
                    property bool moved: false
                    cursorShape: pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor
                    onPressed: mouse => {
                        origin=mapToItem(row,mouse.x,0).x; initial=modelData.offset; moved=false
                    }
                    onPositionChanged: mouse => {
                        if (!pressed) return
                        const delta=mapToItem(row,mouse.x,0).x-origin
                        if (Math.abs(delta)>3) moved=true
                        if (moved) clipBox.x=Math.max(0,Math.min(row.width-2,initial*row.width/win.span+delta))
                    }
                    onReleased: mouse => {
                        if (moved) ed.moveTrack(rows.visual,index,Math.round(clipBox.x*win.span/row.width))
                        else ed.seek(Math.floor(mapToItem(row,mouse.x,0).x*win.span/row.width))
                    }
                    onDoubleClicked: mouse => { if (rows.visual) ed.splitVisual(index,Math.floor(mapToItem(row,mouse.x,0).x*win.span/row.width)) }
                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                    onClicked: mouse => { if (mouse.button===Qt.RightButton) menu.popup() }
                    Menu {
                        id: menu
                        MenuItem { text: rows.visual ? "Taille · 50 %" : "Volume · 50 %"; onTriggered: ed.adjustTrack(rows.visual,index,50) }
                        MenuItem { text: rows.visual ? "Taille · 75 %" : "Volume · 75 %"; onTriggered: ed.adjustTrack(rows.visual,index,75) }
                        MenuItem { text: rows.visual ? "Taille · 100 %" : "Volume · 100 %"; onTriggered: ed.adjustTrack(rows.visual,index,100) }
                        MenuItem { text:"Retirer la piste"; onTriggered: rows.visual ? ed.removeVisual(index) : ed.removeAudio(index) } }
                }
            }
        }
    }
    FileDialog {id: pick; fileMode: FileDialog.OpenFiles; title: "Importer un média"; nameFilters: ["Tous les médias (*)", "Photos (*.jpg *.jpeg *.png *.heic *.heif *.avif *.webp *.tif *.bmp)", "Diaporamas et PDF (*.pdf *.pptx *.ppt *.pps *.ppsx *.odp)", "Audio (*.mp3 *.m4a *.aac *.wav *.ogg *.flac *.opus *.amr)", "Vidéo (*.mov *.mp4 *.m4v *.mkv *.webm *.avi *.3gp)", "Tous les fichiers (*)"]; onAccepted: win.importFiles(selectedFiles)}
    FileDialog {id: save; title: win.exportFull ? "Exporter le montage" : "Exporter la sélection"; fileMode: FileDialog.SaveFile; defaultSuffix: "mp4"; nameFilters: ["Vidéo MP4 (*.mp4)"]; onAccepted: ed.render(selectedFile,win.exportFull)}
    Shortcut {sequence: "Ctrl+O"; enabled: !ed.busy; onActivated: pick.open()}
    Shortcut {sequence: "Space"; onActivated: ed.toggle()}
    Shortcut {sequence: "I"; onActivated: ed.mark(true)}
    Shortcut {sequence: "O"; onActivated: ed.mark(false)}
    Shortcut {sequence: "Left"; onActivated: ed.seek(ed.cursor-1)}
    Shortcut {sequence: "Right"; onActivated: ed.seek(ed.cursor+1)}
    DropArea {anchors.fill: parent; onDropped: drop=>{if(drop.hasUrls && !ed.busy) win.importFiles(drop.urls)}}
    ColumnLayout {
        anchors.fill: parent; anchors.margins: 14; spacing: 10
        RowLayout {
            Layout.fillWidth: true; Layout.preferredHeight: 44; spacing: 10
            Txt {text: "Logixel"; font.family: "Georgia"; font.pixelSize: 25}
            Rectangle {Layout.leftMargin: 7; width: 1; height: 22; color: "#545454"}
            Txt {text: "Montage"; color: win.soft}
            Item {Layout.fillWidth: true}
            Action {text: ed.preparing?"Annuler l’import":ed.busy?"Annuler l’export":"Exporter en MP4"; accent: true; enabled: ed.count>0 || ed.busy; onClicked: { if (ed.busy) ed.cancel(); else { win.exportFull=true; save.open() } }}
        }
        RowLayout {
            Layout.fillWidth: true; Layout.fillHeight: true; spacing: 8
            Card {Layout.preferredWidth: Math.min(244,win.width*0.19); Layout.fillHeight: true
                ColumnLayout {anchors.fill: parent; anchors.margins: 16; spacing: 14
                    Cap {text: "Médias"}
                    Action {text: "+   Importer"; enabled: !ed.busy; Layout.fillWidth: true; onClicked: pick.open()}
                    Rectangle {Layout.fillWidth: true; height: 1; color: "#383838"}
                    Action { text: "+ À la tête de lecture"; Layout.fillWidth: true; enabled: win.chosen.length>0 && !ed.busy; onClicked: win.addChosen(ed.cursor) }
                    GridView {
                        id: shelf
                        objectName: "mediaShelf"
                        Layout.fillWidth: true; Layout.fillHeight: true
                        model: ed.library; clip: true
                        cellWidth: width >= 176 ? width/2 : width
                        cellHeight: 87
                        delegate: Item {
                            required property var modelData
                            width: shelf.cellWidth-4; height: 84
                            Rectangle { width: parent.width; height: 56; color: "#303030"
                                Image { anchors.fill: parent; source: modelData.image; fillMode: Image.PreserveAspectFit }
                                Txt { visible: modelData.image.toString()===""; anchors.centerIn: parent; text: "Audio" }
                            }
                            Txt { y: 58; width: parent.width; text: modelData.name; font.pixelSize: 12 }
                            Rectangle {
                                anchors.fill: parent; color: "transparent"
                                border.width: win.chosen.some(m=>m.url.toString()===modelData.url.toString()) ? 2 : 0
                                border.color: win.ink
                            }
                            MouseArea {
                                anchors.fill: parent; enabled: !ed.busy; preventStealing: true
                                property bool dragging: false
                                property point initial
                                function destination(mouse) {
                                    const point=mapToItem(workspace,mouse.x,mouse.y)
                                    const rulerPoint=mapToItem(ruler,mouse.x,mouse.y)
                                    return point.y>=0 && point.y<workspace.height && rulerPoint.x>=0 && rulerPoint.x<=ruler.width
                                         ? Math.round(rulerPoint.x*win.span/ruler.width) : -1
                                }
                                onPressed: mouse=>{
                                    initial=Qt.point(mouse.x,mouse.y); dragging=false
                                    const current=win.chosen
                                    const found=current.some(m=>m.url.toString()===modelData.url.toString())
                                    if (mouse.modifiers & Qt.ControlModifier)
                                        win.chosen=found ? current.filter(m=>m.url.toString()!==modelData.url.toString()) : current.concat([modelData])
                                    else if (!found || current.length===1) win.chosen=[modelData]
                                }
                                onPositionChanged: mouse=>{
                                    if (!pressed) return
                                    if (Math.abs(mouse.x-initial.x)+Math.abs(mouse.y-initial.y)>6) dragging=true
                                    if (dragging) win.hoverFrame=destination(mouse)
                                }
                                onReleased: mouse=>{
                                    const frame=destination(mouse)
                                    if (dragging && frame>=0) win.addChosen(frame)
                                    win.hoverFrame=-1
                                }
                                onCanceled: win.hoverFrame=-1
                            }
                        }
                    }
                }
            }
            Card {Layout.fillWidth: true; Layout.fillHeight: true
                ColumnLayout {anchors.fill: parent; anchors.margins: 12; spacing: 8
                    Cap {text: "Aperçu"}
                    Rectangle {Layout.fillWidth: true; Layout.fillHeight: true; color: "#161616"; radius: 4; clip: true
                        Preview {id: ed; objectName: "editor"; anchors.fill: parent}
                        MouseArea {
                            anchors.fill: parent
                            enabled: ed.count > 0 && !ed.busy
                            onDoubleClicked: ed.splitPreview()
                        }
                        Column {visible: !ed.count; anchors.centerIn: parent; spacing: 8
                            Txt {anchors.horizontalCenter: parent.horizontalCenter; text: ed.preparing?"Préparation de la vidéo":"Votre premier montage"; font.pixelSize: 20}
                            Txt {anchors.horizontalCenter: parent.horizontalCenter; text: ed.preparing?"Préparation du média":"Importez un média pour commencer."; color: win.soft}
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
                    Cap {text: "Propriétés"}
                    Txt {text: "Source"; font.weight: Font.DemiBold}
                    Txt {text: ed.description||"—"; color: win.soft; Layout.fillWidth: true; wrapMode: Text.Wrap}
                    Rectangle {Layout.fillWidth: true; height: 1; color: "#383838"}
                    Txt {text: "Export"; font.weight: Font.DemiBold}
                    Txt {text: "MP4 · H.264 / AAC\n1080p · 30 i/s"; color: win.soft; lineHeight: 1.3}
                    Item {Layout.fillHeight: true}
                }
            }
        }
        Card {id: workspace; Layout.fillWidth: true; Layout.preferredHeight: 208 + Math.min(ed.audioTracks.length,2)*34 + Math.min(ed.visualTracks.length,2)*34
            ColumnLayout {anchors.fill: parent; anchors.margins: 14; spacing: 7
                RowLayout {Layout.fillWidth: true; Cap {text:win.hoverFrame>=0 ? "Déposer à " + win.tc(win.hoverFrame) : "Montage"} Item {Layout.fillWidth:true}
                    Action {text:"Exporter la sélection"; enabled: ed.count>0 && !ed.busy; onClicked: { win.exportFull=false; save.open() } }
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
                            anchors.bottom: parent.bottom; color: "#8a8a87"
                            Txt {
                                visible: index%5===0 && index<5*ruler.divisions && ed.count>0
                                anchors.bottom: parent.top
                                text: win.tc(Math.round(win.span*index/(ruler.divisions*5)))
                                font.family: "Consolas"; font.pixelSize: 11; color: win.soft
                            }
                        }
                    }
                }
                ClipRows { visual: true }
                Rectangle {id: track; objectName:"track"; Layout.fillWidth:true; Layout.fillHeight:true; color:"#292929"; radius:4; clip:true
                    Rectangle {visible: ed.count>0; x:track.width*ed.first/Math.max(1,win.span); width:track.width*(ed.limit-ed.first)/Math.max(1,win.span); height:parent.height; color:"#50504d"; border.color:win.mint; radius:4}
                    Repeater {
                        model: ed.audioOnly ? [] : ed.segmentStarts
                        delegate: Item {
                            required property int index
                            required property int modelData
                            x: track.width * modelData / ed.count
                            width: track.width * Math.max(0, Math.min(ed.segmentStarts[index + 1] ?? ed.baseFrames,ed.baseFrames) - modelData) / ed.count
                            height: track.height
                            clip: true
                            Image {
                                visible: !ed.audioOnly && width > 0
                                width: Math.min(64,parent.width / 4); height: parent.height
                                source: ed.thumbnail; fillMode: Image.PreserveAspectFit
                            }
                            Rectangle { visible: index > 0; width: 2; height: parent.height; color: win.ink }
                            Txt {
                                anchors.centerIn: parent
                                width: Math.max(0, parent.width - 12)
                                horizontalAlignment: Text.AlignHCenter
                                text: ed.audioOnly ? "Audio · " + ed.name : (ed.segmentStarts.length > 1 ? "Vidéo · Segment " + (index + 1) : "Vidéo · " + ed.name)
                            }
                        }
                    }
                    Txt {anchors.centerIn:parent; visible: !ed.count; text:"Glissez un média ici"; color:win.soft}
                    Rectangle {visible: ed.count>0; x:(track.width-2)*ed.cursor/Math.max(1,ed.count-1); width:2; height:parent.height; color:"#eeeeea"}
                    MouseArea {
                        anchors.fill: parent
                        enabled: ed.count > 0 && !ed.busy && !ed.audioOnly
                        function frameAt(x) { return Math.max(0, Math.min(ed.count - 1, Math.floor(x * win.span / width))) }
                        onPressed: mouse => ed.selectAt(frameAt(mouse.x))
                        onPositionChanged: mouse => { if (pressed) ed.selectAt(frameAt(mouse.x)) }
                        onDoubleClicked: mouse => { if (ed.baseFrames) ed.splitAt(frameAt(mouse.x)) }
                        ToolTip.visible: containsMouse && !pressed
                        hoverEnabled: true
                        ToolTip.delay: 800
                        ToolTip.text: "Double-cliquez pour scinder à cette image"
                    }
                }
                Rectangle {
                    id: linked
                    objectName: "linkedAudio"
                    visible: ed.linkedAudio
                    Layout.fillWidth: true; Layout.preferredHeight: 28
                    color: "#233332"; clip: true
                    Image { width: parent.width*ed.baseFrames/Math.max(1,win.span); height: parent.height; source: ed.linkedWave; fillMode: Image.Stretch; opacity: 0.35 }
                    Repeater {
                        model: ed.segmentStarts
                        delegate: Rectangle {
                            required property int index
                            required property int modelData
                            x: linked.width * modelData / ed.count
                            width: linked.width * Math.max(0,Math.min(ed.segmentStarts[index+1] ?? ed.baseFrames,ed.baseFrames)-modelData) / ed.count
                            height: linked.height; color: "transparent"; border.color: "#678780"; clip: true
                            Txt { anchors.centerIn: parent; width: Math.max(0,parent.width-8); horizontalAlignment: Text.AlignHCenter; text: ed.audioOnly ? ed.name : "Son lié · " + (index+1) }
                        }
                    }
                    MouseArea {
                        anchors.fill: parent; enabled: !ed.busy
                        function frameAt(x) { return Math.min(ed.count-1, Math.floor(x * win.span / width)) }
                        onPressed: mouse => ed.selectAt(frameAt(mouse.x))
                        onDoubleClicked: mouse => { if (ed.baseFrames) ed.splitAt(frameAt(mouse.x)) }
                    }
                }
                ClipRows { visual: false }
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
