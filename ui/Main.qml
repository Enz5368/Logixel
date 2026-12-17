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
    property var clipSelection: []
    property var chosen: []
    property string expandedDoc:""
    function assetKey(a) { return a.url.toString()+"#"+(a.page??"all") }
    function rank(a) { return chosen.findIndex(m=>assetKey(m)===assetKey(a)) }
    property int activeLane:0
    property int hoverLane:0
    property real dragX:0
    Timer {
        interval:45; repeat:true; running:win.hoverFrame>=0 && (win.dragX<18 || win.dragX>ruler.width-18)
        onTriggered:{
            const step=Math.max(1,Math.round(win.span/90))
            win.viewStart=Math.max(0,win.viewStart+(win.dragX<18?-step:step))
            win.hoverFrame=win.snapped(win.viewStart+win.dragX*win.span/ruler.width)
        }
    }
    property bool sourceView:false
    property int activeVisual:-1
    function showTimeline() {
        if (sourceMonitor.playing) sourceMonitor.toggle()
        sourceView=false
    }
    property real hoverFrame: -1
        property real zoom: 1
    property int viewStart: 0
    property bool magnetic: false
    readonly property int extent: ed.baseFrames ? ed.count : Math.max(900,ed.count+150)
    readonly property int span: Math.max(1,Math.round(extent/zoom))
    function snapped(frame) {
        frame=Math.max(0,Math.round(frame))
        if (!magnetic) return frame
        let nearest=frame, distance=7*span/Math.max(1,ruler.width)
        for (const clip of ed.visualTracks.concat(ed.audioTracks))
            for (const edge of [clip.offset,clip.offset+clip.frames]) {
                let d=Math.abs(edge-frame)
                if (d<distance) { distance=d; nearest=edge }
            }
        return nearest
    }
    function changeZoom(factor) {
        const focus=Math.max(viewStart,Math.min(viewStart+span,ed.cursor))
        zoom=Math.max(1,Math.min(32,zoom*factor))
        viewStart=Math.max(0,Math.min(extent-span,focus-Math.round(span/2)))
    }
    function addChosen(frame,lane) {
        showTimeline()
        if (lane===undefined) lane=win.activeLane
        for (const asset of chosen) {
            if (asset.page!==undefined ? ed.placePage(asset.url,asset.page,frame,lane) : ed.insertSource(asset.url,frame,lane)) frame += asset.frames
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
        function onMissingSource(path) { relocate.title="Retrouver "+path; relocate.open() }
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
        property var groups: {
            const clips=visual?ed.visualTracks:ed.audioTracks, result=[]
            for (let n=0;n<clips.length;++n) {
                const lane=visual?clips[n].lane:n
                let group=result.find(g=>g.lane===lane)
                if (!group) {group={lane:lane,clips:[]}; result.push(group)}
                if (visual && clips[n].audio) group.linked=true
                group.clips.push(Object.assign({clipIndex:n},clips[n]))
            }
            return result
        }
        model:groups
        function laneAt(item,x,y) {
            const point=item.mapToItem(contentItem,x,y)
            const ix=indexAt(point.x,point.y)
            return ix>=0?groups[ix].lane:(groups.length?groups[0].lane-1:0)
        }
        verticalLayoutDirection: visual ? ListView.BottomToTop : ListView.TopToBottom
        visible: count > 0
        Layout.fillWidth: true
        readonly property int trackHeight: visual && groups.some(g=>g.linked) ? 66 : 34
        readonly property int visibleHeight: Math.min(2,count)*trackHeight
        Layout.preferredHeight: visibleHeight
        clip: true
        ScrollBar.vertical: ScrollBar {}
        delegate: Item {
            id: laneRow
            required property var modelData
            width: rows.width; height: rows.trackHeight
            Repeater {
                model: laneRow.modelData.clips
                delegate: Item {
                    id:row
                    required property var modelData
                    readonly property int index:modelData.clipIndex
                    width:rows.width; height:rows.trackHeight
            Rectangle {
                id: clipBox
                property real translation:0
                x: (modelData.offset-win.viewStart) * row.width / Math.max(1,win.span)+translation
                width: Math.max(3,modelData.frames * row.width / Math.max(1,win.span))
                height: rows.visual && modelData.audio ? 63 : 31; clip: true; radius: 3
                border.width:win.clipSelection.includes(modelData.id)?2:0
                border.color:win.mint
                color: rows.visual ? "#494655" : "#304442"
                Image {
                    width: rows.visual ? Math.min(56,parent.width) : parent.width
                    height: 31
                    source: rows.visual ? modelData.thumb : modelData.wave
                    opacity: rows.visual ? 1 : 0.3
                    fillMode: rows.visual ? Image.PreserveAspectCrop : Image.Stretch
                }
                Txt {
                    anchors.left: parent.left; anchors.right: parent.right; height:31; anchors.leftMargin: rows.visual ? 60 : 8
                    verticalAlignment: Text.AlignVCenter
                    text: modelData.name
                }
                Rectangle {
                    visible: rows.visual && !!modelData.audio
                    y: 33; width: parent.width; height: 29
                    color: "#385650"; clip: true
                    Image {
                        x: rows.visual ? -row.width*modelData.in/Math.max(1,win.span) : 0
                        width: rows.visual ? row.width*modelData.sourceFrames/Math.max(1,win.span) : 0
                        height: parent.height; source: modelData.wave; fillMode: Image.Stretch
                        opacity: 0.6
                    }
                    Rectangle {
                        x: 6; anchors.verticalCenter: parent.verticalCenter
                        width: linkedLabel.implicitWidth+10; height: 19
                        visible: parent.width>=width+12
                        radius: 3; color: "#cc203632"
                        Txt {
                            id: linkedLabel
                            anchors.centerIn: parent
                            font.pixelSize: 11
                            text: modelData.silent ? "Son lié · source silencieuse" : "Son lié"
                        }
                    }
                }
                MouseArea {
                    anchors.fill: parent; enabled: !ed.busy
                    property real origin
                    property int initial
                    property bool moved: false
                    cursorShape: pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor
                    onPressed: mouse => {
                        win.showTimeline()
                        const id=modelData.id
                        if (mouse.modifiers & Qt.ControlModifier)
                            win.clipSelection=win.clipSelection.includes(id)?win.clipSelection.filter(v=>v!==id):win.clipSelection.concat([id])
                        else if (!win.clipSelection.includes(id)) win.clipSelection=[id]
                        if (rows.visual) {win.activeVisual=index; win.activeLane=modelData.lane}
                        origin=mapToItem(row,mouse.x,0).x; initial=modelData.offset; moved=false
                    }
                    onPositionChanged: mouse => {
                        if (!pressed) return
                        const delta=mapToItem(row,mouse.x,0).x-origin
                        if (Math.abs(delta)>3 || Math.abs(mouse.y-height/2)>height) moved=true
                        if (moved) clipBox.translation=Math.max(-initial*row.width/win.span,delta)
                    }
                    onReleased: mouse => {
                        if (moved) {
                            const frame=win.snapped(win.viewStart+clipBox.x*win.span/row.width)
                            clipBox.translation=0
                            if (win.clipSelection.length>1) ed.moveSelection(win.clipSelection,frame-initial)
                            else if (rows.visual) ed.relocateVisual(index,frame,rows.laneAt(this,mouse.x,mouse.y))
                            else ed.moveTrack(false,index,frame)
                        }
                        else ed.seek(win.viewStart+Math.floor(mapToItem(row,mouse.x,0).x*win.span/row.width))
                    }
                    onCanceled:clipBox.translation=0
                    onDoubleClicked: mouse => { const frame=win.viewStart+Math.floor(mapToItem(row,mouse.x,0).x*win.span/row.width); if (rows.visual) ed.splitVisual(index,frame); else ed.splitAudio(index,frame) }
                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                    onClicked: mouse => { if (mouse.button===Qt.RightButton) menu.popup() }
                    Menu {
                        id: menu
                        MenuItem {text:"Fondu entrée et sortie · 1 s";onTriggered:ed.fadeClip(rows.visual,index,30)}
                        MenuItem {text:"Retirer les fondus";onTriggered:ed.fadeClip(rows.visual,index,0)}
                        MenuItem {text:"Copier";onTriggered:ed.copyClip(rows.visual,index)}
                        MenuItem {text:"Dupliquer";onTriggered:{ed.copyClip(rows.visual,index);ed.pasteClip(modelData.offset+modelData.frames)}}
                        MenuItem {text:"Transformer…";visible:rows.visual;onTriggered:geometryDialog.edit(index)}
                        MenuItem { text:"Détacher le son"; visible: rows.visual && !!modelData.audio; onTriggered: ed.detachAudio(index) }
                        MenuItem { text:"Monter la piste"; visible: rows.visual; enabled:index<ed.visualTracks.length-1; onTriggered: ed.raiseLayer(index,1) }
                        MenuItem { text:"Descendre la piste"; visible: rows.visual; enabled:index>0; onTriggered: ed.raiseLayer(index,-1) }
                        MenuItem { text: rows.visual ? "Taille · 50 %" : "Volume · 50 %"; onTriggered: ed.adjustTrack(rows.visual,index,50) }
                        MenuItem { text: rows.visual ? "Taille · 75 %" : "Volume · 75 %"; onTriggered: ed.adjustTrack(rows.visual,index,75) }
                        MenuItem { text: rows.visual ? "Taille · 100 %" : "Volume · 100 %"; onTriggered: ed.adjustTrack(rows.visual,index,100) }
                        MenuItem {text:"Supprimer et refermer l’espace";visible:rows.visual;onTriggered:ed.rippleRemove(index)}
                        MenuItem { text:"Retirer le clip"; onTriggered: rows.visual ? ed.removeVisual(index) : ed.removeAudio(index) } }
                }
                Repeater {
                    model: clipBox.width>18 ? 2 : 0
                    delegate: Rectangle {
                        required property int index
                        x: index===0 ? 0 : clipBox.width-width
                        width: 5; height: parent.height; color: "#aaa6ba"
                        MouseArea {
                            anchors.fill: parent; cursorShape: Qt.SizeHorCursor
                            property real origin
                            onPressed: mouse=>origin=mapToItem(row,mouse.x,0).x
                            onReleased: mouse=>ed.trimClip(rows.visual,row.index,index===0,Math.round((mapToItem(row,mouse.x,0).x-origin)*win.span/row.width))
                        }
                    }
                }
            }
        }
    }
        }
    }
    FileDialog {id: projectOpen; nameFilters:["Projet Logixel (*.logixel)"]; onAccepted: ed.openProjectWindow(selectedFile)}
    FileDialog {id:relocate; onAccepted:ed.replacementChosen(selectedFile); onRejected:ed.replacementChosen("")}
    FileDialog {id:derived;property bool animated:false;fileMode:FileDialog.SaveFile;defaultSuffix:animated?"mp4":"mov"
        onAccepted:ed.generateMedia(win.chosen[0].url,selectedFile,animated)}
    FileDialog {id:motionFile;fileMode:FileDialog.SaveFile;defaultSuffix:"mp4";title:"Enregistrer la composante animée"
        onAccepted:ed.generateMedia(win.chosen[0].url,selectedFile,false,true)}
    Dialog {id:effects;modal:true;anchors.centerIn:parent;title:"Variante du média";standardButtons:Dialog.Ok|Dialog.Cancel
        onAccepted:effectFile.open()
        GridLayout {columns:2
            Label{text:"Vitesse (%)"} SpinBox{id:speed;from:25;to:400;value:100;editable:true}
            Label{text:"Saturation (%)"} SpinBox{id:saturation;from:0;to:200;value:100;editable:true}
            Label{text:"Contraste (%)"} SpinBox{id:contrast;from:50;to:200;value:100;editable:true}
        }
    }
    FileDialog {id:effectFile;fileMode:FileDialog.SaveFile;defaultSuffix:"mp4";onAccepted:ed.effectMedia(win.chosen[0].url,selectedFile,speed.value/100,saturation.value/100,contrast.value/100)}
    Dialog {
        id:geometryDialog; modal:true; anchors.centerIn:parent; title:"Transformer le visuel"
        property int active:-1
        function edit(i) {const l=ed.visualTracks[i]; active=i; px.value=l.x*100;py.value=l.y*100;sc.value=l.size;rot.value=l.rotation;alpha.value=l.opacity;crop.value=l.crop;open()}
        standardButtons:Dialog.Ok|Dialog.Cancel
        onAccepted:ed.transformClip(active,px.value/100,py.value/100,sc.value,rot.value,alpha.value,crop.value)
        GridLayout {columns:2
            Label{text:"Centre horizontal (%)"} SpinBox{id:px;editable:true;to:100}
            Label{text:"Centre vertical (%)"} SpinBox{id:py;editable:true;to:100}
            Label{text:"Taille (%)"} SpinBox{id:sc;editable:true;from:10;to:100}
            Label{text:"Rotation (°)"} SpinBox{id:rot;editable:true;from:-180;to:180}
            Label{text:"Opacité (%)"} SpinBox{id:alpha;editable:true;to:100}
            Label{text:"Recadrage centré (%)"} SpinBox{id:crop;editable:true;to:90}
        }
    }
    Dialog {
        id:captureDialog; modal:true; anchors.centerIn:parent; title:"Enregistrer"
        property var devices: ({})
        onOpened:devices=ed.captureDevices()
        ColumnLayout {
            ComboBox {id:mode; model:["Écran","Webcam","Voix off"]; Layout.fillWidth:true}
            ComboBox {id:camera;visible:mode.currentIndex===1;model:captureDialog.devices.cameras||[];Layout.fillWidth:true}
            ComboBox {id:mic;model:["Sans micro"].concat(captureDialog.devices.mics||[]);Layout.fillWidth:true}
            Label {visible:mode.currentIndex===2;text:"Voix off à "+win.tc(ed.cursor)}
            Button {text:"Choisir le fichier et démarrer…";enabled:(mode.currentIndex!==1||camera.currentIndex>=0)&&(mode.currentIndex!==2||mic.currentIndex>0)
                onClicked:recordFile.open()}
        }
    }
    FileDialog {id:recordFile;fileMode:FileDialog.SaveFile;defaultSuffix:mode.currentIndex===2?"wav":"mp4"
        onAccepted:{captureDialog.close();ed.record(mode.currentText,camera.currentText,mic.currentIndex>0?mic.currentText:"",selectedFile)}}
    FileDialog {id:srt; title:"Importer des sous-titres"; nameFilters:["Sous-titres (*.srt)"]; onAccepted:ed.importSrt(selectedFile)}
    Dialog {
        id:captionDialog; modal:true; anchors.centerIn:parent; title:"Titres et sous-titres"
        property int active:-1
        function edit(i) {
            active=i; const c=i<0?null:ed.captions[i]
            body.text=c?c.text:""; at.value=c?c.at:ed.cursor; length.value=c?c.length:90; sub.checked=c?c.subtitle:false
        }
        onOpened:edit(-1)
        ColumnLayout {
            ComboBox {model:["Nouveau texte"].concat(ed.captions.map(c=>c.text)); onActivated:index=>captionDialog.edit(index-1); Layout.preferredWidth:350}
            TextArea {id:body; placeholderText:"Texte à afficher"; Layout.fillWidth:true; wrapMode:TextEdit.Wrap}
            CheckBox {id:sub;text:"Sous-titre en bas de l’image"}
            RowLayout {Label{text:"Début (image)"} SpinBox{id:at;to:3000000;editable:true} Label{text:"Durée (images)"} SpinBox{id:length;from:1;to:3000000;editable:true}}
            RowLayout {
                Button {text:"Appliquer";enabled:body.text.trim().length>0;onClicked:{ed.setCaption(captionDialog.active,body.text,at.value,length.value,sub.checked);captionDialog.close()}}
                Button {text:"Supprimer";enabled:captionDialog.active>=0;onClicked:{ed.removeCaption(captionDialog.active);captionDialog.close()}}
                Button {text:"Importer SRT…";onClicked:{captionDialog.close();srt.open()}}
                Button {text:"Transcrire le montage";enabled:ed.count>0 && !ed.busy;onClicked:{captionDialog.close();ed.transcribe()}}
            }
        }
    }
    FileDialog {id: projectSave; property bool portable:false; fileMode: FileDialog.SaveFile; defaultSuffix:"logixel"; nameFilters:["Projet Logixel (*.logixel)"]; onAccepted: ed.saveProject(selectedFile,portable)}
    Shortcut {sequence:"Ctrl+S"; enabled:!ed.busy; onActivated:{projectSave.portable=false; projectSave.open()}}
    Shortcut {sequence:"Ctrl+Z"; onActivated:ed.undoEdit(false)}
    Shortcut {sequence:"Ctrl+Y"; onActivated:ed.undoEdit(true)}
    Shortcut {sequence:"Ctrl+V";enabled:!ed.busy;onActivated:ed.pasteClip(ed.cursor)}
    FileDialog {id: pick; fileMode: FileDialog.OpenFiles; title: "Importer un média"; nameFilters: ["Tous les médias (*)", "Photos (*.jpg *.jpeg *.png *.heic *.heif *.avif *.webp *.tif *.bmp)", "Diaporamas et PDF (*.pdf *.pptx *.ppt *.pps *.ppsx *.odp)", "Audio (*.mp3 *.m4a *.aac *.wav *.ogg *.flac *.opus *.amr)", "Vidéo (*.mov *.mp4 *.m4v *.mkv *.webm *.avi *.3gp)", "Tous les fichiers (*)"]; onAccepted: win.importFiles(selectedFiles)}
    FileDialog {id: save; title: win.exportFull ? "Exporter le montage" : "Exporter la sélection"; fileMode: FileDialog.SaveFile; defaultSuffix: outputType.currentText; nameFilters: [outputType.currentText.toUpperCase()+" (*."+outputType.currentText+")"]; onAccepted: ed.render(selectedFile,win.exportFull,outW.value,outH.value,outFps.value,rate.value,hdrProfile.currentIndex===1)}
    Shortcut {sequence: "Ctrl+O"; enabled: !ed.busy; onActivated: pick.open()}
    Shortcut {sequence: "Space"; onActivated: win.sourceView?sourceMonitor.toggle():ed.toggle()}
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
            Action {text:"Texte";enabled:!ed.busy;onClicked:captionDialog.open()}
            Action {text:ed.recording?"Arrêter la capture":"Capturer";enabled:!ed.busy||ed.recording;onClicked:ed.recording?ed.finishRecording():captureDialog.open()}
            Action {text:"Projet"; onClicked:projectMenu.popup()
                Menu {id:projectMenu
                    MenuItem {text:"Modèle · Reportage";onTriggered:ed.applyTemplate(0)}
                    MenuItem {text:"Modèle · Chapitres";onTriggered:ed.applyTemplate(1)}
                    MenuItem {text:"Ouvrir un projet…"; onTriggered:projectOpen.open()}
                    MenuItem {text:"Enregistrer…"; enabled:!ed.busy; onTriggered:{projectSave.portable=false;projectSave.open()}}
                    MenuItem {text:"Copie transportable…"; enabled:!ed.busy; onTriggered:{projectSave.portable=true;projectSave.open()}}
                    MenuItem {text:"Récupérer une session…"; onTriggered:{projectOpen.currentFolder=ed.recoveryFolder();projectOpen.open()}}
                    MenuItem {text:"Annuler la modification"; onTriggered:ed.undoEdit(false)}
                    MenuItem {text:"Rétablir"; onTriggered:ed.undoEdit(true)}
                }
            }
            Item {Layout.fillWidth: true}
            Action {text: ed.preparing?"Annuler l’import":ed.busy?"Annuler l’export":"Exporter le montage"; accent: true; enabled: ed.count>0 || ed.busy; onClicked: { if (ed.busy) ed.cancel(); else { win.exportFull=true; save.open() } }}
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
                        model: {
                            const items=[]
                            for (const asset of ed.library) {
                                items.push(asset)
                                if (asset.pages && asset.url.toString()===win.expandedDoc)
                                    asset.pages.forEach((image,i)=>items.push(Object.assign({},asset,{page:i,image:image,frames:150,name:"Page "+(i+1)})))
                            }
                            return items
                        }
                        clip: true
                        cellWidth: width >= 176 ? width/2 : width
                        cellHeight: 87
                        delegate: Item {
                            required property var modelData
                            width: shelf.cellWidth-4; height: 84
                            Rectangle { width: parent.width; height: 56; color: "#303030"
                                Image { anchors.fill: parent; source: modelData.image; fillMode: Image.PreserveAspectFit }
                                Txt { visible: modelData.image.toString()===""; anchors.centerIn: parent; text: "Audio" }
                            }
                            Txt { y: 71; width: parent.width; color:win.soft; text:modelData.frames?win.tc(modelData.frames):''; font.pixelSize:10 }
                            Txt { y: 58; width: parent.width; text:(win.chosen.length>1 && win.rank(modelData)>=0?(win.rank(modelData)+1)+". ":"")+modelData.name; font.pixelSize: 12 }
                            Rectangle {
                                anchors.fill: parent; color: "transparent"
                                border.width: win.rank(modelData)>=0 ? 2 : 0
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
                                         ? win.snapped(win.viewStart+rulerPoint.x*win.span/ruler.width) : -1
                                }
                                onPressed: mouse=>{
                                    initial=Qt.point(mouse.x,mouse.y); dragging=false
                                    const current=win.chosen
                                    const found=win.rank(modelData)>=0
                                    if (mouse.modifiers & Qt.ControlModifier)
                                        win.chosen=found ? current.filter(m=>win.assetKey(m)!==win.assetKey(modelData)) : current.concat([modelData])
                                    else if (!found || current.length===1) win.chosen=[modelData]
                                }
                                onPositionChanged: mouse=>{
                                    if (!pressed) return
                                    if (Math.abs(mouse.x-initial.x)+Math.abs(mouse.y-initial.y)>6) dragging=true
                                    if (dragging) {
                                        win.dragX=mapToItem(ruler,mouse.x,mouse.y).x
                                        win.hoverLane=visualRows.laneAt(this,mouse.x,mouse.y)
                                        win.hoverFrame=destination(mouse)
                                    }
                                }
                                onReleased: mouse=>{
                                    const frame=destination(mouse)
                                    if (dragging && frame>=0) win.addChosen(frame,visualRows.laneAt(this,mouse.x,mouse.y))
                                    else if (!dragging && !(mouse.modifiers & Qt.ControlModifier))
                                        {win.sourceView=ed.previewAsset(modelData.url,sourceMonitor); if(modelData.page!==undefined) sourceMonitor.seek(modelData.page*150)}
                                    win.hoverFrame=-1
                                }
                                onCanceled: win.hoverFrame=-1
                            }
                        }
                    }
                    Action {visible:win.chosen.length===1 && !!win.chosen[0].motion;text:"Extraire la séquence animée…";onClicked:motionFile.open()}
                    Action {visible:win.chosen.length===1 && !!win.chosen[0].pages;text:win.expandedDoc===win.chosen[0]?.url.toString()?"Masquer les pages":"Afficher les pages";onClicked:win.expandedDoc=win.expandedDoc===win.chosen[0].url.toString()?"":win.chosen[0].url.toString()}
                    Action {visible:win.chosen.length===1 && /\.(pptx?|ppsx?)$/i.test(win.chosen[0].url.toString());enabled:!ed.busy;text:"Version animée…";onClicked:{derived.animated=true;derived.open()}}
                    Action {visible:win.chosen.length===1 && win.chosen[0].image.toString()!=="";enabled:!ed.busy;text:"Détourer…";onClicked:{derived.animated=false;derived.open()}}
                    Action {visible:win.chosen.length===1 && win.chosen[0].image.toString()!=="";enabled:!ed.busy;text:"Vitesse et couleur…";onClicked:effects.open()}
                }
            }
            Card {Layout.fillWidth: true; Layout.fillHeight: true
                ColumnLayout {anchors.fill: parent; anchors.margins: 12; spacing: 8
                    Cap {text: win.sourceView?"Aperçu du média":"Aperçu du montage"}
                    Rectangle {Layout.fillWidth: true; Layout.fillHeight: true; color: "#161616"; radius: 4; clip: true
                        Preview {id: ed; objectName: "editor"; anchors.fill: parent}
                        Rectangle {anchors.fill:parent;color:"#161616";visible:win.sourceView}
                        Preview {id:sourceMonitor;anchors.fill:parent;visible:win.sourceView}
                        MouseArea {
                            anchors.fill: parent
                            enabled: ed.count > 0 && !ed.busy && !win.sourceView
                            onDoubleClicked: ed.splitPreview()
                        }
                        Item {
                            id:canvasBounds
                            anchors.centerIn:parent
                            width:Math.min(parent.width,parent.height*720/406);height:width*406/720
                            property var selectedClip:ed.visualTracks[win.activeVisual]
                            visible:!win.sourceView && !!selectedClip && ed.cursor>=selectedClip.offset && ed.cursor<selectedClip.offset+selectedClip.frames
                            Rectangle {
                                id:handles
                                property real cx:canvasBounds.selectedClip?canvasBounds.selectedClip.x:0.5
                                property real cy:canvasBounds.selectedClip?canvasBounds.selectedClip.y:0.5
                                property real factor:canvasBounds.selectedClip?canvasBounds.selectedClip.size:100
                                property real angle:canvasBounds.selectedClip?canvasBounds.selectedClip.rotation:0
                                x:cx*parent.width-width/2;y:cy*parent.height-height/2
                                width:canvasBounds.selectedClip?Math.min(parent.width,parent.height*canvasBounds.selectedClip.aspect)*factor/100:0
                                height:canvasBounds.selectedClip?width/canvasBounds.selectedClip.aspect:0
                                rotation:angle;color:"transparent";border.width:1;border.color:"white"
                                function commit(cx1,cy1,size1,rotation1,crop1) {
                                    if (canvasBounds.selectedClip) ed.transformClip(win.activeVisual,cx1,cy1,size1,rotation1,canvasBounds.selectedClip.opacity,crop1)
                                }
                                MouseArea {
                                    anchors.fill:parent;cursorShape:Qt.SizeAllCursor;property point initial
                                    onPressed:m=>initial=mapToItem(canvasBounds,m.x,m.y)
                                    onReleased:m=>{
                                        const p=mapToItem(canvasBounds,m.x,m.y),dx=p.x-initial.x,dy=p.y-initial.y
                                        if (Math.abs(dx)+Math.abs(dy)>2) handles.commit(handles.cx+dx/canvasBounds.width,handles.cy+dy/canvasBounds.height,handles.factor,handles.angle,canvasBounds.selectedClip.crop)
                                    }
                                    onDoubleClicked:ed.splitPreview()
                                }
                                Repeater {
                                    model:["Taille","Rotation","Recadrage"]
                                    delegate:Rectangle {
                                        required property int index
                                        required property string modelData
                                        x:index===0?parent.width-8:index===1?parent.width/2-8:0
                                        y:index===0?parent.height-8:0;width:16;height:16;color:"white";border.color:"#222"
                                        MouseArea {
                                            anchors.fill:parent;hoverEnabled:true;ToolTip.visible:containsMouse;ToolTip.text:modelData
                                            property point startPoint
                                            onPressed:m=>startPoint=mapToItem(canvasBounds,m.x,m.y)
                                            onReleased:m=>{
                                                const p=mapToItem(canvasBounds,m.x,m.y),l=canvasBounds.selectedClip
                                                if(!l)return
                                                const x=l.x*canvasBounds.width,y=l.y*canvasBounds.height
                                                const d=Math.hypot(p.x-x,p.y-y)/Math.max(1,Math.hypot(startPoint.x-x,startPoint.y-y))
                                                const angle=Math.atan2(p.y-y,p.x-x)-Math.atan2(startPoint.y-y,startPoint.x-x)
                                                handles.commit(l.x,l.y,index===0?Math.round(l.size*d):l.size,index===1?Math.round(l.rotation+angle*180/Math.PI):l.rotation,index===2?Math.round(l.crop+(1-d)*100):l.crop)
                                            }
                                        }
                                    }
                                }
                            }
                        }
                        Column {visible: !ed.count && !win.sourceView; anchors.centerIn: parent; spacing: 8
                            Txt {anchors.horizontalCenter: parent.horizontalCenter; text: ed.preparing?"Préparation de la vidéo":"Votre premier montage"; font.pixelSize: 20}
                            Txt {anchors.horizontalCenter: parent.horizontalCenter; text: ed.preparing?"Préparation du média":"Importez un média pour commencer."; color: win.soft}
                        }
                    }
                    RowLayout {Layout.fillWidth: true
                        Action {text: (win.sourceView?sourceMonitor.playing:ed.playing)?"Pause":"Lecture"; enabled: win.sourceView||ed.count>0; onClicked: win.sourceView?sourceMonitor.toggle():ed.toggle()}
                        Action {visible:win.sourceView;text:"Revenir au montage";onClicked:win.showTimeline()}
                        Item {Layout.fillWidth: true}
                        Txt {text: win.tc(win.sourceView?sourceMonitor.cursor:ed.cursor); font.family: "Consolas"; color: win.mint}
                    }
                }
            }
            Card {Layout.preferredWidth: Math.min(230,win.width*0.19); Layout.fillHeight: true
                ScrollView {
                    id: inspector
                    anchors.fill: parent
                    anchors.margins: 12
                    clip: true
                    contentWidth: availableWidth
                    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                    ColumnLayout {
                        width: inspector.availableWidth-10
                        spacing: 6
                    Cap {text: "Propriétés"}
                    Txt {text: "Source"; font.weight: Font.DemiBold}
                    Txt {text: ed.description||"—"; color: win.soft; Layout.fillWidth: true; wrapMode: Text.Wrap}
                    Rectangle {Layout.fillWidth: true; height: 1; color: "#383838"}
                    Txt {text: "Export"; font.weight: Font.DemiBold}
                    ComboBox {id:outputType; model:["mp4","gif","wav"]; Layout.fillWidth:true}
                    ComboBox {id:hdrProfile;visible:outputType.currentText==="mp4";model:["SDR · H.264","HDR PQ · AV1 10 bits"];Layout.fillWidth:true}
                    ComboBox {visible:outputType.currentText!=="wav";model:["16:9","9:16","1:1","Personnalisé"]; currentIndex:3
                        onActivated:i=>{if(i<3){outW.value=i===0?1920:1080;outH.value=i===1?1920:1080}}}
                    GridLayout {
                        columns:2
                        visible:outputType.currentText!=="wav"
                        Txt {text:"Largeur"} SpinBox {id:outW;from:2;to:4096;stepSize:2;value:1920;editable:true}
                        Txt {text:"Hauteur"} SpinBox {id:outH;from:2;to:4096;stepSize:2;value:1080;editable:true}
                        Txt {text:"Images/s"} SpinBox {id:outFps;from:1;to:60;value:30;editable:true}
                        Txt {text:"Mbit/s";visible:rate.visible} SpinBox {id:rate;from:1;to:100;value:8;editable:true;visible:outputType.currentText==="mp4"}
                    }
                    }
                }
            }
        }
        Card {id: workspace; Layout.fillWidth: true; Layout.preferredHeight: (ed.baseFrames || !ed.count ? 208 : 148) + audioRows.visibleHeight + visualRows.visibleHeight
            Rectangle {
                visible:ed.count>0 && ed.cursor>=win.viewStart && ed.cursor<win.viewStart+win.span
                x:ruler.parent.x+ruler.x+ruler.width*(ed.cursor-win.viewStart)/win.span
                y:ruler.parent.y+ruler.y
                width:2; height:(audioRows.visible?audioRows.y+audioRows.height:track.y+track.height)-ruler.y
                color:win.ink; z:3
            }
            ColumnLayout {anchors.fill: parent; anchors.margins: 14; spacing: 7
                RowLayout {Layout.fillWidth: true; Cap {text:win.hoverFrame>=0 ? "Piste "+win.hoverLane+" · "+win.tc(win.hoverFrame) : "Montage"} Item {Layout.fillWidth:true}
                    Action {text:"−";implicitWidth:32;onClicked:win.changeZoom(0.5)}
                    Action {text:"+";implicitWidth:32;onClicked:win.changeZoom(2)}
                    Action {text:win.magnetic?"Aimant actif":"Aimant inactif";onClicked:win.magnetic=!win.magnetic}
                    Action {text:"Exporter la sélection"; enabled: ed.count>0 && !ed.busy; onClicked: { win.exportFull=false; save.open() } }
                    Action {text:"Entrée  [I]"; enabled: ed.count>0 && !ed.busy; onClicked: ed.mark(true)}
                    Action {text:"Sortie  [O]"; enabled: ed.count>0 && !ed.busy; onClicked: ed.mark(false)}
                }
                Item {
                    Rectangle {
                        visible:win.hoverFrame>=0
                        x:(win.hoverFrame-win.viewStart)*parent.width/win.span
                        width:Math.max(3,Math.min(parent.width-x,win.chosen.reduce((n,a)=>n+(a.frames||0),0)*parent.width/win.span))
                        height:parent.height;color:"#554e756b";border.color:win.mint;z:2
                    }
                    id: ruler
                    Rectangle {
                        visible: !ed.baseFrames && (ed.first>0 || ed.limit<ed.count)
                        readonly property int leftFrame: Math.max(ed.first,win.viewStart)
                        readonly property int rightFrame: Math.min(ed.limit,win.viewStart+win.span)
                        x: (leftFrame-win.viewStart)*parent.width/win.span
                        width: Math.max(0,rightFrame-leftFrame)*parent.width/win.span
                        anchors.bottom: parent.bottom
                        height: 3
                        color: "#9bc8bc"
                        z: 1
                    }
                    MouseArea {
                        anchors.fill: parent
                        enabled: ed.count>0 && !ed.busy
                        function scrub(x) {
                            win.showTimeline()
                            ed.selectAt(Math.max(0,Math.min(ed.count-1,win.viewStart+Math.floor(x*win.span/width))))
                        }
                        onPressed: mouse=>scrub(mouse.x)
                        onPositionChanged: mouse=>{ if (pressed) scrub(mouse.x) }
                    }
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
                                text: win.tc(win.viewStart+Math.round(win.span*index/(ruler.divisions*5)))
                                font.family: "Consolas"; font.pixelSize: 11; color: win.soft
                            }
                        }
                    }
                }
                ScrollBar {
                    Layout.fillWidth:true; visible:win.zoom>1; orientation:Qt.Horizontal
                    size:1/win.zoom; position:win.viewStart/Math.max(1,win.extent);policy:ScrollBar.AlwaysOn
                    onPositionChanged:if(pressed) win.viewStart=Math.round(position*win.extent)
                }
                ClipRows { id:visualRows; visual: true }
                Rectangle {id: track; objectName:"track"; Layout.fillWidth:true; Layout.fillHeight:true; color:ed.baseFrames || !ed.count ? "#292929" : "transparent"; radius:4; clip:true
                    Rectangle {visible: ed.baseFrames>0; x:track.width*(ed.first-win.viewStart)/Math.max(1,win.span); width:track.width*(ed.limit-ed.first)/Math.max(1,win.span); height:parent.height; color:"#50504d"; border.color:win.mint; radius:4}
                    Repeater {
                        model: ed.audioOnly || !ed.baseFrames ? [] : ed.segmentStarts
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

                    MouseArea {
                        anchors.fill: parent
                        enabled: ed.count > 0 && !ed.busy && !ed.audioOnly
                        function frameAt(x) { return Math.max(0, Math.min(ed.count - 1, win.viewStart+Math.floor(x * win.span / width))) }
                        onPressed: mouse => ed.selectAt(frameAt(mouse.x))
                        onPositionChanged: mouse => { if (pressed) ed.selectAt(frameAt(mouse.x)) }
                        onDoubleClicked: mouse => { if (ed.baseFrames) ed.splitAt(frameAt(mouse.x)) }
                        ToolTip.visible: ed.baseFrames>0 && containsMouse && !pressed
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
                        function frameAt(x) { return Math.min(ed.count-1, win.viewStart+Math.floor(x * win.span / width)) }
                        onPressed: mouse => ed.selectAt(frameAt(mouse.x))
                        onDoubleClicked: mouse => { if (ed.baseFrames) ed.splitAt(frameAt(mouse.x)) }
                    }
                }
                ClipRows { id:audioRows; visual: false }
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
