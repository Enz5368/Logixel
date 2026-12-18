import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs
import Logixel 1.0

ApplicationWindow {
    id: win
    property bool quitAfterSave:false
    property bool closingConfirmed:false
    onClosing: event=>{
        if (closingConfirmed) return
        if (ed.busy || ed.recording || ed.tracking || ed.masking) {
            event.accepted=false
            notify("Une opération est en cours. Terminez-la avant de fermer.")
        } else if (ed.dirty) {
            event.accepted=false
            closingDialog.open()
        }
    }
    Dialog {
        id:closingDialog;modal:true;anchors.centerIn:parent
        title:"Enregistrer les modifications ?"
        footer:DialogButtonBox {
            Button {text:"Annuler";onClicked:closingDialog.close()}
            Button {text:"Quitter sans enregistrer";onClicked:{win.closingConfirmed=true;win.close()}}
            Button {text:"Enregistrer…";onClicked:{closingDialog.close();win.quitAfterSave=true;projectSave.portable=false;projectSave.open()}}
        }
    }
    function editMarker(frame) {
        markerBox.frame=frame
        markerName.text=ed.markers.find(m=>m.frame===frame)?.label || ""
        markerBox.open()
        markerName.forceActiveFocus()
    }
    Dialog {
        id:markerBox;property int frame:0
        title:"Marqueur · "+win.tc(frame);modal:true;anchors.centerIn:parent
        TextField {id:markerName;width:280;maximumLength:80;placeholderText:"Nom du marqueur";onAccepted:if(text.trim())markerBox.accept()}
        onAccepted:ed.setMarker(frame,markerName.text)
        footer:DialogButtonBox {
            Button {text:"Supprimer";onClicked:{ed.setMarker(markerBox.frame,"");markerBox.close()}}
            Button {text:"Annuler";onClicked:markerBox.close()}
            Button {text:"Valider";enabled:!!markerName.text.trim();onClicked:markerBox.accept()}
        }
    }
    Shortcut {sequence:win.prefs.markerKey;enabled:ed.count>0 && !ed.busy && !win.typing && !guard.visible;onActivated:win.editMarker(ed.cursor)}
    Shortcut {sequence:"Shift+Delete";enabled:!win.typing && !guard.visible && win.clipSelection.length>0;onActivated:win.deleteClips(win.clipSelection,true)}

    width: 1240; height: 780; minimumWidth: 850; minimumHeight: 610
    visible: true; title: (ed.dirty?"● ":"")+"Logixel · Montage"
    color: "#101011"
    readonly property color ink: "#f2f0eb"
    readonly property color soft: "#a3a3a8"
    readonly property color mint: "#d8c9ac"
    font.family: "Segoe UI"
    palette.window:"#19191b"
    palette.windowText:ink
    palette.button:"#28282b"
    palette.buttonText:ink
    palette.base:"#101011"
    palette.text:ink
    palette.highlight:mint
    palette.highlightedText:"#101011"
    palette.placeholderText:soft
    palette.light:"#343438"
    palette.mid:"#343438"
    palette.dark:"#19191b"
    palette.toolTipBase:"#28282b"
    palette.toolTipText:ink
    Preferences {id:settings;objectName:"appearance"}
    readonly property var prefs:settings.prefs
    readonly property bool effects:systemMotion && prefs.motion===0 && !prefs.economy && prefs.intensity>0 && visibility!==Window.Minimized
    readonly property bool waves:win.effects && win.prefs.liquid && !ed.playing && !sourceMonitor.playing
    readonly property int motionTime:win.prefs.motion===2?0:win.effects?150:win.prefs.motion===1 && systemMotion?75:0
    property int undoRevision:-1
    property bool showProperties:true
    function notify(message,undo=false) {
        if (toast.visible && !undo) {
            messages=messages.concat([message]).slice(-3)
            return
        }
        undoRevision=undo?ed.revision:-1
        notification.text=message
        toast.open()
        dismiss.restart()
    }
    Timer {id:dismiss;interval:5000;onTriggered:toast.close()}
    Popup {
        id:toast
        onClosed:{
            if (win.messages.length) {
                const next=win.messages[0]
                win.messages=win.messages.slice(1)
                Qt.callLater(win.notify,next)
            }
        }
        x:(win.width-width)/2; y:win.height-height-24
        closePolicy:Popup.NoAutoClose
        enter:Transition {NumberAnimation {property:"opacity";from:0;to:1;duration:win.motionTime}}
        exit:Transition {NumberAnimation {property:"opacity";to:0;duration:win.motionTime}}
        RowLayout {
            Label {id:notification;Layout.maximumWidth:win.width-210;wrapMode:Text.Wrap}
            Button {visible:win.undoRevision>=0 && win.undoRevision===ed.revision;text:"Annuler";enabled:!ed.busy;onClicked:{toast.close();win.history(false)}}
            Button {text:"×";onClicked:toast.close()}
        }
    }
    Guard {
        id:guard
        objectName:"deletionGuard"
        onClosed:Qt.callLater(win.nextImport)
        prefs:win.prefs; waves:win.waves; focusedWindow:win.active;revision:ed.revision
    }
    function deleteClips(ids,ripple=false,lane=false,key=false) {
        const targets=ids.slice()
        if (!targets.length || ed.busy) return
        const title=lane?"Supprimer la piste ?":ripple?"Supprimer et refermer l’espace ?":targets.length===1?"Supprimer ce clip ?":"Supprimer "+targets.length+" clips ?"
        guard.request(title,lane?"lane":"clip",()=>{
            rememberPositions()
            if (!ed.eraseClips(targets,ripple)) {notify("Sélection modifiée");return}
            clipSelection=[];activeId=""
            notify(lane?"Piste supprimée":"Sélection supprimée",true)
        },key)
    }
    function removeFromLibrary(asset) {
        const count=ed.uses(asset.url)
        if (count) {notify("Ce média est utilisé "+count+" fois. Retire ses clips avant de le retirer de la bibliothèque.");return}
        guard.request("Retirer "+asset.name+" ?","asset",()=>{
            if (ed.removeAsset(asset.url)) {showTimeline();chosen=[];notify("Média retiré de la bibliothèque",true)}
        })
    }
    Item {
        id:timelineFocus
        Keys.onPressed:e=>{
            if (e.key===Qt.Key_Delete) {
                e.accepted=true
                if (!e.isAutoRepeat && win.selectedFx>=0) win.removeFx(win.selectedFx,true)
                else if (!e.isAutoRepeat) win.deleteClips(win.clipSelection,false,false,true)
            }
        }
        Keys.onReleased:e=>{if(e.key===Qt.Key_Delete && !e.isAutoRepeat && guard.keyboard) guard.close()}
    }
    onClipSelectionChanged:if (guard.visible) guard.close()
    FileDialog {
        id:trash
        title:"Placer un projet dans la corbeille"
        nameFilters:["Projet Logixel (*.logixel)"]
        onAccepted:{
            const url=selectedFile
            guard.request("Corbeille · "+decodeURIComponent(url.toString().split("/").pop()),"project",()=>{
                notify(ed.trashProject(url)?"Projet placé dans la corbeille":"Impossible de déplacer ce projet")
            })
        }
    }
    property var importQueue:[]
    property var failures:[]
    signal imported(string url)
    signal clipsChanged()
    property var messages:[]
    property bool importing:false
    property bool cancelling:false
    property string query:""
    property string category:"Tous"
    property int ordering:0
    property bool clipMenuVisible: false
    property var clipSelection: []
    property var previousOffsets:({})
    Timer {id:resetAnimation;interval:205;onTriggered:win.previousOffsets=({})}
    function rememberPositions() {
        const offsets={}
        for (const clip of ed.visualTracks.concat(ed.audioTracks)) offsets[clip.id]=clip.offset
        previousOffsets=offsets
    }
    function history(redo) {
        rememberPositions()
        ed.undoEdit(redo)
    }
    property string activeId:""
    property var chosen: []
    property string expandedDoc:""
    function assetKey(a) { return a.url.toString()+"#"+(a.page??"all") }
    function rank(a) { return chosen.findIndex(m=>assetKey(m)===assetKey(a)) }
    property int activeLane:0
    property int selectedFx:-1
    function removeFx(i,key=false) {
        guard.request("Supprimer cet effet ?","clip",()=>{
            ed.editEffect(i,"",0,0,0,0)
            notify("Effet supprimé",true)
        },key)
    }
    property bool soundPanel:false
    onSelectedFxChanged:pickingColor=false
    property bool pickingColor:false
    property bool fxGrid:false
    property bool fxPanel:false
    property int fxDrop:-1
    readonly property var presets:[
        ["blur","Flou",60],["cutout","Détourage IA",100],["green","Fond vert",55],
        ["mono","Noir et blanc",100],["mirror","Miroir",100],["negative","Négatif",100],
        ["pixel","Pixelisation",100],["vertical","Miroir vertical",100],["opacity","Transparence",50],
        ["warm","Chaleur",65],["cold","Teinte froide",65],["sepia","Sépia",100],
        ["contrast","Contraste",35],["saturate","Saturation",50],["light","Éclaircir",45],["darken","Assombrir",45],
        ["phase","Inversion de phase",100],
        ["quiet","Atténuer",65],["boost","Amplifier",50],["mute","Silence",100],
        ["highpass","Coupe-bas · 120 Hz",100],["lowpass","Son étouffé",100],
        ["monoAudio","Mono",100],["left","Vers la gauche",100],["right","Vers la droite",100]
    ]
    readonly property var transitions:[["cross","Fondu enchaîné",30],["black","Fondu au noir",30],["flash","Flash blanc",16],["defocus","Flou",30],["wipe","Balayage",30]]
    function fxName(type) { if (type==="black") return "Noir";if(type==="white")return "Blanc";return presets.find(p=>p[0]===type)?.[1] || type }
    function audioFx(type) { return presets.slice(16).some(p=>p[0]===type) }
    function placeFx(preset,at,lane,hitId="") {
        if (fxCategory.currentIndex===8) {
            if (!ed.transition(lane,at,preset[2],preset[0])) notify(ed.status,false)
            else {showTimeline();selectFx(ed.effects.length-1)}
            return
        }
        const audio=audioFx(preset[0])
        const clips=ed.visualTracks.filter(c=>at>=c.offset && at<c.offset+c.frames)
        const valid=(audio?ed.audioTracks.concat(clips.filter(c=>c.audio)):clips).filter(c=>at>=c.offset && at<c.offset+c.frames)
        const target=valid.find(c=>c.id===hitId)
        const visual=clips.find(c=>c.lane===lane) || clips[clips.length-1]
        if (!audio && !visual) {notify("Dépose l’effet sur une image ou une vidéo.",false);return}
        if (at>=ed.count) {notify("Place l’effet dans le montage.",false);return}
        showTimeline()
        const length=target?target.offset+target.frames-at:Math.min(150,ed.count-at)
        ed.attachEffect(preset[0],at,length,audio?0:visual.lane,preset[2],target?target.id:"")
        if (ed.effects.length) selectFx(ed.effects.length-1)
        prefs.fxHistory=JSON.stringify([preset[0]].concat(JSON.parse(prefs.fxHistory).filter(v=>v!==preset[0])))
        ed.seek(at)
        Qt.callLater(()=>fxRows.positionViewAtEnd())
    }
    property string fxId:""
    function selectFx(i) {
        win.clipSelection=[]
        win.activeId=""
        fxId=ed.effects[i]?.id || ""
        selectedFx=i
        win.showProperties=true
        timelineFocus.forceActiveFocus()
    }
    function fold(s) {return s.normalize("NFD").replace(/[\u0300-\u036f]/g,"").toLowerCase()}
    function fxTags(type) {
        return ({blur:"gaussian gaussien",cutout:"suppression du fond background ia",green:"chroma key",
            pixel:"pixelate masquer",mirror:"flip",quiet:"volume",boost:"volume",opacity:"fondu fade"})[type] || ""
    }
    property int hoverLane:0
    property real dragY:0
    property bool bypass:false
    Timer {
        interval:80;repeat:true;running:win.hoverFrame>=0 && visualRows.contentHeight>visualRows.height && win.dragY>=0 && win.dragY<=visualRows.height
        onTriggered:{
            if (win.dragY<10) visualRows.contentY=Math.max(visualRows.originY,visualRows.contentY-8)
            else if(win.dragY>visualRows.height-10) visualRows.contentY=Math.min(visualRows.originY+visualRows.contentHeight-visualRows.height,visualRows.contentY+8)
            win.hoverLane=visualRows.laneAt(visualRows,win.dragX,win.dragY)
        }
    }
    property real dragX:0
    Timer {
        interval:45; repeat:true; running:win.hoverFrame>=0 && (win.dragX<18 || win.dragX>ruler.width-18)
        onTriggered:{
            const step=Math.max(1,Math.round(win.span/90))
            win.viewStart=Math.max(0,win.viewStart+(win.dragX<18?-step:step))
            win.hoverFrame=win.snapped(win.viewStart+win.dragX*win.span/ruler.width,win.bypass?Qt.AltModifier:0)
        }
    }
    property bool immersive:false
    property int oldVisibility:Window.Windowed
    function fullscreen() {
        if (!immersive) {oldVisibility=visibility;immersive=true;showFullScreen()}
        else {immersive=false;visibility=oldVisibility}
    }
    Shortcut {sequence:"F11";onActivated:win.fullscreen()}
    Shortcut {sequence:"Escape";enabled:win.immersive && !guard.visible;onActivated:win.fullscreen()}
    property bool sourceView:false
    readonly property int activeVisual:ed.visualTracks.findIndex(c=>c.id===win.activeId)
    function showTimeline() {
        if (sourceMonitor.playing) sourceMonitor.toggle()
        sourceView=false
    }
    readonly property int dropLength: chosen.reduce((n,a)=>n+(a.kind==="Audio"?0:(a.frames||0)),0)
    property real hoverFrame: -1
    property real zoom: 1
    property real zoomFocus:0
    property real zoomFraction:0.5
    Behavior on zoom {
        enabled:win.effects && win.hoverFrame<0
        NumberAnimation {duration:150;easing.type:Easing.OutCubic}
    }
    onZoomChanged:viewStart=Math.max(0,Math.min(extent-span,zoomFocus-Math.round(span*zoomFraction)))
    property int viewStart: 0
    property bool magnetic: prefs.magnet
    readonly property var snapPoints:{
        const points=ed.markers.map(m=>({frame:m.frame}))
        for (const c of ed.visualTracks.concat(ed.audioTracks)) {
            points.push({id:c.id,frame:c.offset},{id:c.id,frame:c.offset+c.frames})
        }
        for (const c of ed.captions) points.push({frame:c.at},{frame:c.at+c.length})
        return points.sort((a,b)=>a.frame-b.frame)
    }
    readonly property int extent: ed.baseFrames ? ed.count : Math.max(900,ed.count+150)
    readonly property int span: Math.max(1,Math.round(extent/zoom))
    property int snapFrame:-1
    property bool movingClip:false
    property real dragOffset:0
    property int lastSnap:-1
    onHoverFrameChanged:{
        if (hoverFrame<0) lastSnap=-1
        else if (snapFrame!==lastSnap) {
            lastSnap=snapFrame
            if (lastSnap>=0 && effects) snapPulse.restart()
        }
    }
    property int cutFrame:0
    function snapped(frame,modifiers=0,length=dropLength,moving=false) {
        frame=Math.max(0,Math.round(frame))
        snapFrame=-1
        if (!magnetic || (modifiers & Qt.AltModifier)) return frame
        let nearest=frame, distance=7*span/Math.max(1,ruler.width)
        const markers=[0,ed.cursor,ed.first,ed.limit,ed.count]
        for (const target of [frame,frame+length]) {
            let lo=0,hi=snapPoints.length
            while (lo<hi) {
                const mid=(lo+hi)>>1
                if (snapPoints[mid].frame<target-distance) lo=mid+1
                else hi=mid
            }
            for (let i=lo;i<snapPoints.length && snapPoints[i].frame<target+distance;++i) {
                const point=snapPoints[i]
                if (!moving || !clipSelection.includes(point.id)) markers.push(point.frame)
            }
        }
        for (const edge of markers) {
            for (const candidate of [edge,edge-length]) {
                const d=Math.abs(candidate-frame)
                if (candidate>=0 && d<distance) {distance=d;nearest=candidate;snapFrame=edge}
            }
        }
        return nearest
    }
    function changeZoom(factor,fraction=0.5) {
        zoomFocus=viewStart+span*fraction
        zoomFraction=fraction
        zoom=Math.max(1,Math.min(32,zoom*factor))

    }
    property string lastPlaced:""
    function addChosen(frame,lane) {
        showTimeline()
        if (lane===undefined) lane=win.activeLane
        lastPlaced=ed.insertSelection(chosen,frame,lane)
    }
    property bool exportFull: true
    function importFiles(urls) {
        const queued=importQueue.slice()
        for (const url of urls) {
            if (queued.some(m=>m.url.toString()===url.toString())) continue
            const name=url.toString().split("/").pop().replace(/%20/g," ")
            queued.push({url:url,name:name,waiting:true})
        }
        importQueue=queued
        Qt.callLater(nextImport)
    }
    function nextImport() {
        if (ed.busy || importing || guard.visible || !importQueue.length) return
        importing=true
        cancelling=false
        ed.queueSource(importQueue[0].url)
    }
    function cancelImport(i) {
        if (i===0 && importing) {cancelling=true;ed.cancel()}
        else importQueue=importQueue.filter((_,index)=>index!==i)
    }
    Connections {
        target:ed
        function onMediaChanged() {
            win.selectedFx=win.fxId?ed.effects.findIndex(f=>f.id===win.fxId):-1
            win.clipsChanged()
            if (Object.keys(win.previousOffsets).length) resetAnimation.restart()
            if (win.clipSelection.length) {
                const ids=new Set(ed.visualTracks.concat(ed.audioTracks).map(c=>c.id))
                const valid=win.clipSelection.filter(id=>ids.has(id))
                if (valid.length!==win.clipSelection.length) win.clipSelection=valid
            }
        }
        function onMissingSource(path) {relocate.title="Retrouver "+path;relocate.open()}
        function onPrepared(ok) {
            if (!win.importing) return
            const completed=win.importQueue[0].url.toString()
            if (!ok && !win.cancelling)
                win.failures=win.failures.concat([Object.assign({},win.importQueue[0],{failed:true,details:ed.status})])
            win.importQueue=win.importQueue.slice(1)
            win.importing=false
            if (ok && ed.progress<0) Qt.callLater(()=>win.imported(completed))
            if (ok && !win.importQueue.length) win.notify("Import terminé")
            Qt.callLater(win.nextImport)
        }
        function onChanged() {
            if (win.importQueue.length && !ed.busy && !win.importing) Qt.callLater(win.nextImport)
            if (guard.visible && guard.kind==="cancel" && !ed.busy) guard.close()
        }
        function onRendered(ok) {
            if (!exportPanel.rendering) return
            exportPanel.rendering=false
            exportPanel.success=ok
            exportPanel.report=ed.status
            if (!exportPanel.visible) exportPanel.open()
        }
    }
    function soundStatus(clip,label) {
        if (clip.gain===0) return label+" · muet"
        if (clip.waveError) return label+" · onde indisponible"
        if (!clip.wave.toString()) return label+" · analyse…"
        if (clip.silent) return label+" · source silencieuse"
        return label
    }
    function tc(frame) {
        const f=Math.max(0,frame), pad=n=>String(n).padStart(2,"0")
        return pad(Math.floor(f/108000))+":"+pad(Math.floor(f/1800)%60)+":"+pad(Math.floor(f/30)%60)+":"+pad(f%30)
    }
    component Txt: Text { color: win.ink; font.pixelSize: 14; elide: Text.ElideRight }
    component Cap: Txt { color: win.soft; font.pixelSize: 11; font.weight: Font.DemiBold; font.letterSpacing: 0.3 }
    component ClipOption: MenuItem { implicitHeight: visible ? 28 : 0 }
    component MotionMenu: Menu {
        enter:Transition {
            NumberAnimation {property:"opacity";from:0;to:1;duration:win.motionTime}
            NumberAnimation {property:"scale";from:win.effects?0.97:1;to:1;duration:win.motionTime;easing.type:Easing.OutCubic}
        }
        exit:Transition {NumberAnimation {property:"opacity";to:0;duration:win.motionTime/2}}
    }
    component SideGrip: MouseArea {
        required property string setting
        required property Item panel
        property int sign:1
        property real origin
        property real initial
        width:8;height:panel.height;hoverEnabled:true
        cursorShape:Qt.SizeHorCursor
        onPressed:m=>{origin=mapToItem(win.contentItem,m.x,0).x;initial=panel.width}
        onPositionChanged:m=>{
            if(pressed) win.prefs[setting]=Math.round(Math.max(200,Math.min(win.width*.33,initial+sign*(mapToItem(win.contentItem,m.x,0).x-origin))))
        }
        onDoubleClicked:win.prefs[setting]=0
        Rectangle {width:3;height:43;radius:2;anchors.centerIn:parent;color:parent.pressed || parent.containsMouse?win.mint:"#434347"}
        ToolTip.visible:containsMouse && !pressed
        ToolTip.delay:500
        ToolTip.text:"Glisser pour ajuster · Double-clic pour réinitialiser"
    }
    component Card: Rectangle { radius: 6; color: "#19191b"; border.color: "#343438" }
    component Action: Button {
        id: b
        hoverEnabled:true
        ToolTip.visible:hovered && !!text
        ToolTip.delay:500
        ToolTip.text:text==="+"?"Zoom avant":text==="−"?"Zoom arrière":text
        property bool accent: false
        implicitHeight: 36; implicitWidth: Math.max(72, label.implicitWidth+26)
        opacity: enabled ? 1 : 0.4
        scale:down && win.effects?1-0.035*win.prefs.intensity/100:1
        Behavior on scale {NumberAnimation {duration:Math.min(90,win.motionTime);easing.type:Easing.OutCubic}}
        background: Rectangle {radius: 6; Behavior on color {ColorAnimation {duration:win.motionTime}} border.color: b.activeFocus?win.mint:b.accent ? "#d8c9ac" : "#545454"; color: b.accent ? (b.hovered?"#ffffff":win.mint) : (b.hovered?"#28282b":"#19191b")}
        contentItem: Txt { id: label; text: b.text; color: b.accent?"#19191b":win.ink
            horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter; font.weight: Font.DemiBold }
    }
    readonly property string trackHelp: ed.count
        ? "Maj + glisser : sélectionner plusieurs clips.\nCtrl + molette : zoomer au pointeur.\n" + win.prefs.markerKey + " : ajouter un marqueur à la tête de lecture."
        : "Importez un média avec Ctrl + O, puis glissez sa vignette ici pour commencer."
    // One popup for the whole timeline, including projects with many clips.
    ToolTip {
        id: timelineHelp
        objectName: "timelineHelp"
        property Item target: null
        parent: win.contentItem
        readonly property point pointer: target ? target.mapToItem(parent,target.mouseX,target.mouseY) : Qt.point(0,0)
        x: Math.max(8,Math.min(win.width-width-8,pointer.x-24))
        y: pointer.y-height-16
        margins: 8
        delay: 500
        padding: 12
        width: Math.min(364,win.width-16)
        visible: !!target && !win.clipMenuVisible && !ed.busy && !win.movingClip && !marquee.active && win.hoverFrame<0 && !guard.visible
        text: target ? target.hint : ""
        background: Rectangle { radius: 7; color: "#fa242428"; border.color: "#706855" }
        contentItem: Text { text: timelineHelp.text; color: win.ink; font.pixelSize: 13; wrapMode: Text.Wrap; lineHeight: 1.35 }
    }
    component TimelineArea: MouseArea {
        required property string hint
        hoverEnabled: true
        readonly property bool offerHelp: containsMouse && !pressed && !!hint
        onOfferHelpChanged: {
            if (offerHelp) timelineHelp.target=this
            else if (timelineHelp.target===this) timelineHelp.target=null
        }
    }
    component ClipRows: ListView {
        id: rows
        required property bool visual
        property var groups: {
            const clips=visual?ed.visualTracks:ed.audioTracks, result=[], byLane=new Map()
            for (let n=0;n<clips.length;++n) {
                const lane=visual?clips[n].lane:n
                let group=byLane.get(lane)
                if (!group) {group={lane:lane,clips:[]}; byLane.set(lane,group); result.push(group)}
                if (visual && clips[n].audio) group.linked=true
                group.clips.push(Object.assign({clipIndex:n},clips[n]))
            }
            return result
        }
        model:groups
        function clipAt(item,x,y,at) {
            const p=item.mapToItem(contentItem,x,y)
            const ix=indexAt(p.x,p.y)
            if (ix<0 || !visible) return ""
            return groups[ix].clips.find(c=>at>=c.offset && at<c.offset+c.frames)?.id || ""
        }
        function laneAt(item,x,y) {
            const point=item.mapToItem(contentItem,x,y)
            const ix=indexAt(point.x,point.y)
            return ix>=0?groups[ix].lane:(groups.length?groups[0].lane-1:0)
        }
        boundsBehavior: Flickable.StopAtBounds
        flickableDirection: Flickable.VerticalFlick
        interactive: contentHeight > height + 1
        verticalLayoutDirection: visual ? ListView.BottomToTop : ListView.TopToBottom
        visible: count > 0
        Layout.fillWidth: true
        add: Transition {
            NumberAnimation {properties:"opacity";from:0;to:1;duration:win.motionTime}
        }
        displaced: Transition {
            NumberAnimation {properties:"y";duration:win.motionTime;easing.type:Easing.OutCubic}
        }
        readonly property int trackHeight: (visual && groups.some(g=>g.linked) ? 66 : 34)+win.prefs.trackExtra
        readonly property int visibleHeight: Math.min(2,count)*trackHeight
        Layout.fillHeight: true
        Layout.minimumHeight: count ? 30 : 0
        Layout.preferredHeight: count*trackHeight
        Layout.maximumHeight: count*trackHeight
        clip: true
        ScrollBar.vertical: ScrollBar {}
        delegate: Item {
            id: laneRow
            required property var modelData
            width: rows.width; height: rows.trackHeight
            TimelineArea { anchors.fill: parent; acceptedButtons: Qt.NoButton; hint: win.trackHelp }
            Rectangle {
                visible:rows.visual && win.hoverFrame>=0 && win.hoverLane===laneRow.modelData.lane
                x:(win.hoverFrame-win.viewStart)*rows.width/win.span
                width:win.dropLength*rows.width/win.span
                height:parent.height-3;z:2;radius:4
                color:"#674e756b";border.color:win.mint
            }
            Repeater {
                model: laneRow.modelData.clips
                delegate: Item {
                    id:row
                    required property var modelData
                    readonly property int index:modelData.clipIndex
                    width:rows.width; height:rows.trackHeight
            Rectangle {
                id: clipBox
                readonly property string trackKey:rows.visual?"v:"+row.modelData.lane:row.modelData.id
                readonly property var stateFlags:ed.trackFlags[trackKey] || ({})
                readonly property bool locked:!!stateFlags.locked
                opacity:stateFlags.hidden?0.48:locked?0.7:1
                Label {
                    anchors.right:parent.right;anchors.rightMargin:8;z:7
                    color:win.mint;background:Rectangle{color:"#e51b1b1f"}
                    text:[clipBox.locked?"Verrou":"",clipBox.stateFlags.hidden?"Masqué":"",clipBox.stateFlags.mute?"Muet":"",clipBox.stateFlags.solo?"Solo":""].filter(Boolean).join(" · ")
                }
                MouseArea {
                    visible:(!rows.visual || !!row.modelData.audio) && !clipBox.locked && clipBox.width>52
                    enabled:!ed.busy
                    z:5;x:10;width:parent.width-20;height:7
                    property int gain:row.modelData.gain
                    y:parent.height-8-(rows.visual?22:21)*(pressed?gain:row.modelData.gain)/200
                    hoverEnabled:true;cursorShape:Qt.SizeVerCursor
                    Rectangle {anchors.verticalCenter:parent.verticalCenter;width:parent.width;height:parent.containsMouse?2:1;color:"#b5e5d6"}
                    ToolTip.visible:pressed || containsMouse;ToolTip.delay:pressed?0:500
                    ToolTip.text:"Volume du clip : "+gain+" % · Glisser verticalement"
                    onPositionChanged:m=>{if(pressed)gain=Math.max(0,Math.min(200,Math.round((clipBox.height-4-mapToItem(clipBox,0,m.y).y)*200/(rows.visual?22:21))))}
                    onReleased:if(gain!==row.modelData.gain)ed.audioSettings(rows.visual,row.index,gain,row.modelData.fade,row.modelData.fadeOut)
                }
                readonly property bool shifting:rows.visual && win.hoverFrame>=0 && win.hoverLane===modelData.lane && modelData.offset>=win.hoverFrame &&
                    laneRow.modelData.clips.some(c=>c.offset<win.hoverFrame+win.dropLength && c.offset+c.frames>win.hoverFrame)
                property real insertion:shifting?win.dropLength*row.width/win.span:0
                Behavior on insertion {NumberAnimation {duration:win.motionTime;easing.type:Easing.OutCubic}}
                property real translation:win.movingClip && win.clipSelection.includes(row.modelData.id)?win.dragOffset:0
                property real correction:0
                Component.onCompleted:{
                    const previous=win.previousOffsets[modelData.id]
                    if (win.effects && previous!==undefined && previous!==modelData.offset) {
                        correction=(previous-modelData.offset)*row.width/win.span
                        slide.start()
                    }
                }
                NumberAnimation {id:slide;target:clipBox;property:"correction";to:0;duration:180;easing.type:Easing.OutCubic}
                property real entrance:0
                Connections {
                    target:win
                    function onLastPlacedChanged() {
                        if (win.effects && !ed.playing && win.lastPlaced===row.modelData.id) settle.start()
                    }
                }
                NumberAnimation {id:settle;target:clipBox;property:"entrance";from:-7;to:0;duration:180;easing.type:Easing.OutCubic}
                y:entrance
                x: (modelData.offset-win.viewStart) * row.width / Math.max(1,win.span)+translation+insertion+correction
                width: Math.max(3,modelData.frames * row.width / Math.max(1,win.span))
                height: (rows.visual && modelData.audio ? 63 : 31)+win.prefs.trackExtra; clip: true; radius: 3
                scale:translation!==0 && win.effects?1.015:1
                Behavior on scale {NumberAnimation {duration:win.motionTime;easing.type:Easing.OutCubic}}
                color: rows.visual ? "#494655" : "#304442"
                Rectangle {
                    anchors.fill:parent;z:6;radius:4
                    color:"transparent";border.width:2
                    border.color:win.clipSelection.includes(modelData.id)?(guard.visible?"#c76d70":win.mint):"transparent"
                    Behavior on border.color {ColorAnimation {duration:win.motionTime}}
                }
                Image {
                    x:rows.visual?0:-row.width*modelData.in/win.span
                    width: rows.visual ? Math.min(56,parent.width) : row.width*modelData.sourceFrames/win.span
                    height: rows.visual?(row.modelData.audio?31:parent.height):(31+win.prefs.trackExtra)*modelData.gain/100
                    y:rows.visual?0:(parent.height-height)/2
                    source: rows.visual ? modelData.thumb : modelData.wave
                    opacity: rows.visual ? 1 : 0.3
                    fillMode: rows.visual ? Image.PreserveAspectCrop : Image.Stretch
                }
                Txt {
                    anchors.left: parent.left; anchors.right: parent.right; height:31; anchors.leftMargin: rows.visual ? 60 : 8
                    verticalAlignment: Text.AlignVCenter
                    text: rows.visual?modelData.name:win.soundStatus(modelData,modelData.name)
                }
                Rectangle {
                    visible: rows.visual && !!modelData.audio
                    y: 33; width: parent.width; height: parent.height-34
                    color: "#385650"; clip: true
                    Image {
                        x: rows.visual ? -row.width*modelData.in/Math.max(1,win.span) : 0
                        width: rows.visual ? row.width*modelData.sourceFrames/Math.max(1,win.span) : 0
                        height: parent.height*modelData.gain/100; anchors.verticalCenter:parent.verticalCenter; source: modelData.wave; fillMode: Image.Stretch
                        opacity: 0.65; scale:1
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
                            text: win.soundStatus(modelData,"Son lié")
                        }
                    }
                }
                Repeater {
                    model:!clipBox.locked && clipBox.width>30?2:0
                    delegate:Rectangle {
                        required property int index
                        property int fade:index?row.modelData.fadeOut:row.modelData.fade
                        width:9;height:9;radius:5;color:win.mint;z:4
                        y:rows.visual && row.modelData.audio?33:1
                        x:Math.max(6,Math.min(clipBox.width-15,(index?1-fade/row.modelData.frames:fade/row.modelData.frames)*clipBox.width-4))
                        MouseArea {
                            anchors.fill:parent;cursorShape:Qt.SizeHorCursor
                            hoverEnabled:true;ToolTip.visible:pressed || containsMouse;ToolTip.delay:pressed?0:500;ToolTip.text:(index?"Fondu de sortie : ":"Fondu d’entrée : ")+(parent.fade/30).toFixed(2)+" s"
                            onPositionChanged:m=>{
                                if (!pressed) return
                                const x=mapToItem(clipBox,m.x,0).x/clipBox.width
                                parent.fade=Math.round(row.modelData.frames*Math.max(0,Math.min(0.5,index?1-x:x)))
                            }
                            onReleased:ed.audioSettings(rows.visual,row.index,row.modelData.gain,index?row.modelData.fade:parent.fade,index?parent.fade:row.modelData.fadeOut)
                        }
                    }
                }
                TimelineArea {
                    anchors.fill: parent; enabled: !ed.busy
                    hint: clipBox.locked ? "Piste verrouillée. Clic droit → Déverrouiller la piste pour modifier ce clip."
                        : "Glisser à gauche ou à droite : déplacer le clip.\nAlt + glisser : dupliquer sur une nouvelle piste.\nDouble-clic : couper à cet endroit.\nCtrl + clic : ajouter ou retirer de la sélection.\nClic droit : options du clip et de la piste."
                    preventStealing: true
                    property point origin
                    property int initial
                    property bool duplicate: false
                    property bool moved: false
                    function dragFrame(point, modifiers) {
                        return win.snapped(initial+(point.x-origin.x)*win.span/row.width,
                                           duplicate ? Qt.AltModifier : modifiers,modelData.frames,true)
                    }
                    function resetDrag() {
                        win.dragOffset=0
                        win.movingClip=false
                        win.snapFrame=-1
                        moved=false
                    }
                    cursorShape: pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor
                    onPressed: mouse => {
                        win.fxId="";win.selectedFx=-1
                        timelineFocus.forceActiveFocus()
                        win.showTimeline()
                        const id=modelData.id
                        if (mouse.button===Qt.RightButton || (mouse.modifiers & Qt.ShiftModifier)) return
                        if (mouse.modifiers & Qt.ControlModifier)
                            win.clipSelection=win.clipSelection.includes(id)?win.clipSelection.filter(v=>v!==id):win.clipSelection.concat([id])
                        else if (!win.clipSelection.includes(id)) win.clipSelection=[id]
                        if (rows.visual) {win.activeId=id; win.activeLane=modelData.lane}
                        origin=mapToItem(win.contentItem,mouse.x,mouse.y)
                        initial=modelData.offset
                        duplicate=!!(mouse.modifiers & Qt.AltModifier)
                        moved=false
                    }
                    onPositionChanged: mouse => {
                        if (!(pressedButtons & Qt.LeftButton) || clipBox.locked || (mouse.modifiers & Qt.ShiftModifier)) return
                        const point=mapToItem(win.contentItem,mouse.x,mouse.y)
                        if (Math.abs(point.x-origin.x)>3 || (rows.visual && rows.count>1 && Math.abs(point.y-origin.y)>8)) moved=true
                        if (moved) {
                            win.movingClip=true
                            win.dragOffset=(dragFrame(point,mouse.modifiers)-initial)*row.width/win.span
                        }
                    }
                    onReleased: mouse => {
                        if (mouse.button!==Qt.LeftButton) return
                        if (mouse.modifiers & Qt.ShiftModifier) {resetDrag();return}
                        const point=mapToItem(win.contentItem,mouse.x,mouse.y)
                        if (!clipBox.locked && (moved || Math.abs(point.x-origin.x)>3)) {
                            const frame=dragFrame(point,mouse.modifiers)
                            // An empty margin isn't a new lane. Only drop onto an actual visible row.
                            const pos=mapToItem(rows,mouse.x,mouse.y)
                            const dest=rows.indexAt(pos.x+rows.contentX,pos.y+rows.contentY)
                            const lane=rows.visual && dest>=0 && pos.y>=0 && pos.y<rows.height
                                && Math.abs(point.y-origin.y)>8 ? rows.groups[dest].lane : modelData.lane
                            resetDrag()
                            if (duplicate || (mouse.modifiers & Qt.AltModifier)) {
                                const list=rows.visual ? visualRows : audioRows
                                const before=list.count
                                ed.copyClip(rows.visual,index)
                                ed.pasteClip(frame)
                                Qt.callLater(function() {
                                    if (list.count>before) list.positionViewAtEnd()
                                })
                            }
                            else if (win.clipSelection.length>1) ed.moveSelection(win.clipSelection,frame-initial)
                            else if (rows.visual && (lane!==modelData.lane || frame!==initial)) ed.relocateVisual(index,frame,lane)
                            else if (!rows.visual && frame!==initial) ed.moveTrack(false,index,frame)
                        }
                        else if (!(mouse.modifiers & Qt.ControlModifier)) ed.seek(win.viewStart+Math.floor(mapToItem(row,mouse.x,0).x*win.span/row.width))
                    }
                    onCanceled:resetDrag()
                    onDoubleClicked: mouse => { const frame=win.viewStart+Math.floor(mapToItem(row,mouse.x,0).x*win.span/row.width); if (!clipBox.locked && frame>modelData.offset && frame<modelData.offset+modelData.frames) {
                            win.cutFrame=frame
                            if (win.effects) cutPulse.restart()
                            if (rows.visual) ed.splitVisual(index,frame)
                            else ed.splitAudio(index,frame)
                        } }
                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                    onClicked:mouse=>{
                        if (mouse.button!==Qt.RightButton) return
                        menuLoader.active=true
                        const p=mapToItem(win.contentItem,mouse.x,mouse.y)
                        const menu=menuLoader.item
                        menu.popup(Math.max(8,Math.min(p.x,win.width-menu.width-8)),
                                   Math.max(8,Math.min(p.y,win.height-menu.height-8)))
                    }
                    Loader {
                        id:menuLoader
                        function release() {if (item && !item.visible) active=false}
                        active:false
                        sourceComponent:MotionMenu {
                            width: 256
                            onVisibleChanged:win.clipMenuVisible=visible
                            parent: win.contentItem
                            height: Math.min(implicitHeight,win.height-24)
                            onClosed:Qt.callLater(menuLoader.release)
                        ClipOption {text:clipBox.locked?"Déverrouiller la piste":"Verrouiller la piste";onTriggered:ed.toggleTrack(clipBox.trackKey,"locked")}
                        ClipOption {visible:rows.visual;text:clipBox.stateFlags.hidden?"Afficher la piste":"Masquer la piste";onTriggered:ed.toggleTrack(clipBox.trackKey,"hidden")}
                        ClipOption {text:clipBox.stateFlags.mute?"Réactiver le son de la piste":"Rendre la piste muette";onTriggered:ed.toggleTrack(clipBox.trackKey,"mute")}
                        ClipOption {text:clipBox.stateFlags.solo?"Quitter le solo":"Écouter la piste en solo";onTriggered:ed.toggleTrack(clipBox.trackKey,"solo")}
                        MenuSeparator {}

                        ClipOption {text:"Fondu entrée et sortie · 1 s";onTriggered:ed.fadeClip(rows.visual,index,30)}
                        ClipOption {text:"Retirer les fondus";onTriggered:ed.fadeClip(rows.visual,index,0)}
                        ClipOption {text:"Supprimer la piste…";onTriggered:win.deleteClips(laneRow.modelData.clips.map(c=>c.id),false,true)}
                        ClipOption {text:"Répéter le son…";visible:!rows.visual;onTriggered:{repeatAudio.soundIndex=row.index;repeatAudio.open()}}
                        ClipOption {text:"Volume et fondus…";visible:!rows.visual || !!modelData.audio;onTriggered:audioDialog.edit(rows.visual,index,modelData)}
                        ClipOption {
                            visible:!rows.visual || !!modelData.audio
                            text:modelData.gain?"Couper le son":"Rétablir le son"
                            onTriggered:ed.audioSettings(rows.visual,index,modelData.gain?0:100,modelData.fade,modelData.fadeOut)
                        }
                        ClipOption {text:"Copier";onTriggered:ed.copyClip(rows.visual,index)}
                        ClipOption {text:"Dupliquer";onTriggered:{ed.copyClip(rows.visual,index);ed.pasteClip(modelData.offset+modelData.frames)}}
                        ClipOption {text:"Transformer…";visible:rows.visual;onTriggered:geometryDialog.edit(index)}
                        ClipOption { text:"Détacher le son"; visible: rows.visual && !!modelData.audio; onTriggered: ed.detachAudio(index) }
                        ClipOption { text:"Monter la piste"; visible: rows.visual; enabled:index<ed.visualTracks.length-1; onTriggered: ed.raiseLayer(index,1) }
                        ClipOption { text:"Descendre la piste"; visible: rows.visual; enabled:index>0; onTriggered: ed.raiseLayer(index,-1) }
                        ClipOption { text: rows.visual ? "Taille · 50 %" : "Volume · 50 %"; onTriggered: ed.adjustTrack(rows.visual,index,50) }
                        ClipOption { text: rows.visual ? "Taille · 75 %" : "Volume · 75 %"; onTriggered: ed.adjustTrack(rows.visual,index,75) }
                        ClipOption { text: rows.visual ? "Taille · 100 %" : "Volume · 100 %"; onTriggered: ed.adjustTrack(rows.visual,index,100) }
                        ClipOption {text:"Supprimer et refermer l’espace";visible:rows.visual;onTriggered:win.deleteClips([modelData.id],true)}
                        ClipOption { text:"Retirer le clip"; onTriggered:win.deleteClips(win.clipSelection.includes(modelData.id)?win.clipSelection:[modelData.id]) }
                        }
                    }
                }
                Repeater {
                    model: !clipBox.locked && clipBox.width>18 ? 2 : 0
                    delegate: Rectangle {
                        required property int index
                        x: index===0 ? 0 : clipBox.width-width
                        width: 5; height: parent.height; color: "#aaa6ba"
                        MouseArea {
                            anchors.fill: parent; cursorShape: Qt.SizeHorCursor;hoverEnabled:true
                            onContainsMouseChanged:parent.width=containsMouse?8:5
                            property real origin
                            property int delta:0
                            id:trimMouse
                            property url trimImage:""
                            onPressedChanged:if (!pressed) trimImage=""
                            Connections {
                                target:ed
                                function onPreviewReady(url,frame,image) {
                                    if (trimMouse.pressed && row.modelData.url.toString()===url.toString()) trimMouse.trimImage=image
                                }
                            }
                            Popup {
                                visible:parent.pressed && !!parent.trimImage.toString()
                                y:-122;x:-72;padding:2
                                Image {width:144;height:80;source:trimMouse.trimImage;cache:false;fillMode:Image.PreserveAspectFit}
                            }
                            ToolTip.visible:pressed || containsMouse
                            ToolTip.delay:pressed?0:500
                            ToolTip.text:pressed ? win.tc(Math.max(1,row.modelData.frames+(index?delta:-delta)))
                                                : (index ? "Glisser pour ajuster la fin du clip" : "Glisser pour ajuster le début du clip")
                            onPressed:mouse=>{origin=mapToItem(row,mouse.x,0).x;delta=0}
                            onPositionChanged:mouse=>{
                                if (!pressed) return
                                delta=Math.round((mapToItem(row,mouse.x,0).x-origin)*win.span/row.width)
                                if (rows.visual && win.prefs.hover && !win.prefs.economy && !trimPreview.running) trimPreview.start()
                            }
                            Timer {
                                id:trimPreview;interval:65
                                onTriggered:{
                                    const c=row.modelData
                                    const frame=Math.max(0,Math.min(c.sourceFrames-1,c.in+(index?c.frames-1:0)+trimMouse.delta))
                                    ed.hoverPreview(c.url,frame)
                                }
                            }
                            onReleased:mouse=>{
                                trimPreview.stop()
                                ed.trimClip(rows.visual,row.index,index===0,Math.round((mapToItem(row,mouse.x,0).x-origin)*win.span/row.width))
                            }
                        }
                    }
                }
            }
        }
    }
        }
    }
    Dialog {
        id:audioDialog
        modal:true;anchors.centerIn:parent;title:"Volume et fondus"
        standardButtons:Dialog.Ok | Dialog.Cancel
        property int clipIndex
        property bool visual
        function edit(v,i,data) {
            visual=v;clipIndex=i;gain.value=data.gain
            fade.to=Math.floor(data.frames/2);fade.value=data.fade
            open()
        }
        onAccepted:ed.audioSettings(visual,clipIndex,gain.value,fade.value)
        ColumnLayout {
            Label {text:"Volume · "+gain.value+" %"}
            Slider {id:gain;from:0;to:200;stepSize:1}
            Label {text:"Entrée et sortie · "+(fade.value/30).toFixed(2)+" s"}
            Slider {id:fade;from:0;stepSize:1}
        }
    }
    Dialog {
        id:exportPanel
        objectName:"renderDialog"
        width:Math.min(win.width-40,460)
        modal:true;anchors.centerIn:parent
        title:rendering?"Export en cours":success?"Export terminé":"Export interrompu"
        property bool rendering:false
        property bool success:false
        property url file
        property string report
        property double started
        property int elapsed:0
        property string profile
        property int estimate:0
        function begin(url) {
            file=url
            started=Date.now();elapsed=0;success=false
            const codec=outputType.currentText==="wav"?"PCM":outputType.currentText==="gif"?"GIF":hdrProfile.currentIndex?"SVT-AV1":"OpenH264"
            const duration=(win.exportFull?ed.count:ed.limit-ed.first)/30
            estimate=codec==="OpenH264"?Math.round(duration*(rate.value+0.192)/8):0
            profile=codec+(codec==="PCM"?"":" · "+outW.value+" × "+outH.value+" · "+outFps.value+" i/s")
            rendering=ed.render(file,win.exportFull,outW.value,outH.value,outFps.value,rate.value,hdrProfile.currentIndex===1)
            report=ed.status
            open()
        }
        Timer {interval:500;repeat:true;running:exportPanel.rendering;onTriggered:exportPanel.elapsed=Math.floor((Date.now()-exportPanel.started)/1000)}
        ColumnLayout {
            width:parent.width
            Rectangle {
                Layout.fillWidth:true;implicitHeight:120;radius:6;color:"#101011"
                Image {anchors.fill:parent;source:ed.visualTracks.length?ed.visualTracks[0].thumb:"";fillMode:Image.PreserveAspectFit;opacity:0.38}
                Liquid {anchors.fill:parent;visible:exportPanel.rendering;fraction:ed.progress;animate:win.waves;tint:"#886ba99d"}
                Txt {anchors.centerIn:parent;font.pixelSize:28;text:exportPanel.rendering?(ed.progress<0?"…":Math.floor(ed.progress*100)+" %"):exportPanel.success?"✓":"×"}
            }
            Label {text:exportPanel.profile+(exportPanel.estimate>0?" · ≈ "+exportPanel.estimate+" Mo":"")}
            Label {
                visible:exportPanel.rendering
                text:exportPanel.elapsed+" s écoulées"+(ed.speed?" · "+ed.speed:"")+(ed.progress>0.02 && exportPanel.elapsed>0?" · ≈ "+Math.ceil(exportPanel.elapsed*(1-ed.progress)/ed.progress)+" s restantes":"")
            }
            Label {visible:!exportPanel.rendering;Layout.fillWidth:true;wrapMode:Text.WrapAnywhere;text:exportPanel.report}
            RowLayout {
                Button {visible:exportPanel.rendering;text:"Arrêter…";onClicked:guard.request("Arrêter l’export ?","cancel",()=>ed.cancel())}
                Button {visible:!exportPanel.rendering && !exportPanel.success;text:"Réessayer…";onClicked:{exportPanel.close();save.open()}}
                Button {visible:exportPanel.success;text:"Ouvrir";onClicked:ed.openLocal(exportPanel.file,false)}
                Button {visible:exportPanel.success;text:"Dossier";onClicked:ed.openLocal(exportPanel.file,true)}
                Button {text:"Montage";onClicked:exportPanel.close()}
            }
        }
    }
    FileDialog {
        id:findAsset
        property url missing
        onAccepted:{
            win.showTimeline()
            if (ed.relink(missing,selectedFile)) {win.chosen=[];win.notify("Média retrouvé")}
            else win.notify("Relocalisation impossible · "+ed.status)
        }
    }
    Dialog {
        id:repeatAudio
        property int soundIndex:-1
        modal:true;anchors.centerIn:parent;title:"Répétitions supplémentaires"
        standardButtons:Dialog.Ok|Dialog.Cancel
        SpinBox {id:repeatCount;from:1;to:32;value:2;editable:true}
        onAccepted:ed.loopAudio(soundIndex,repeatCount.value)
    }
    FileDialog {id: projectOpen; nameFilters:["Projet Logixel (*.logixel)"]; onAccepted: ed.openProjectWindow(selectedFile)}
    FileDialog {id:relocate; onAccepted:ed.replacementChosen(selectedFile); onRejected:ed.replacementChosen("")}
    FileDialog {id:derived;property bool animated:false;fileMode:FileDialog.SaveFile;defaultSuffix:animated?"mp4":"mov"
        onAccepted:ed.generateMedia(win.chosen[0].url,selectedFile,animated)}
    FileDialog {id:motionFile;fileMode:FileDialog.SaveFile;defaultSuffix:"mp4";title:"Enregistrer la composante animée"
        onAccepted:ed.generateMedia(win.chosen[0].url,selectedFile,false,true)}
    Dialog {
        id:studio
        modal:true;anchors.centerIn:parent;title:"Créer une copie traitée"
        property url sourceFile
        width:Math.min(win.width-40,400)
        standardButtons:Dialog.Ok|Dialog.Cancel
        ColumnLayout {
            anchors.fill:parent
            ComboBox {id:kind;Layout.fillWidth:true;model:["Image et vidéo · MP4","Audio · WAV"]}
            ComboBox {id:recipe;Layout.fillWidth:true;model:ed.treatments(kind.currentIndex===1)}
            Label {text:"Réglage · "+Math.round(strength.value*100)+" %";visible:strength.visible}
            Slider {id:strength;visible:!(kind.currentIndex===1?[21]:[0,9,10,12,13]).includes(recipe.currentIndex);Layout.fillWidth:true;from:0.01;to:1;value:0.6}
            Label {Layout.fillWidth:true;wrapMode:Text.WordWrap;text:"La copie du média entier sera ajoutée à la bibliothèque. Le montage et le fichier source restent intacts."}
        }
        onAccepted:studioSave.open()
    }
    FileDialog {id:studioSave;fileMode:FileDialog.SaveFile;defaultSuffix:kind.currentIndex===1?"wav":"mp4"
        onAccepted:ed.processMedia(studio.sourceFile,selectedFile,kind.currentIndex===1,recipe.currentIndex,strength.value)}
    Dialog {id:variantDialog;modal:true;anchors.centerIn:parent;title:"Variante du média";standardButtons:Dialog.Ok|Dialog.Cancel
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
                Button {text:"Supprimer";enabled:captionDialog.active>=0;onClicked:{const i=captionDialog.active;guard.request("Supprimer le texte ?","clip",()=>{ed.removeCaption(i);captionDialog.close();win.notify("Texte supprimé",true)})}}
                Button {text:"Importer SRT…";onClicked:{captionDialog.close();srt.open()}}
                Button {text:"Transcrire le montage";enabled:ed.count>0 && !ed.busy;onClicked:{captionDialog.close();ed.transcribe()}}
            }
        }
    }
    FileDialog {id: projectSave; property bool portable:false; fileMode: FileDialog.SaveFile; defaultSuffix:"logixel"; nameFilters:["Projet Logixel (*.logixel)"]; onRejected:win.quitAfterSave=false
        onAccepted: {
            const quit=win.quitAfterSave
            win.quitAfterSave=false
            if (ed.saveProject(selectedFile,portable)) {
                win.notify("✓  Projet enregistré")
                if (quit) win.close()
            } else win.notify(ed.status)
        }}
    Shortcut {sequence:"Ctrl+S"; enabled:!ed.busy; onActivated:{projectSave.portable=false; projectSave.open()}}
    Shortcut {sequence:"Ctrl+Z";enabled:!typing && !guard.visible;onActivated:win.history(false)}
    Shortcut {sequence:"Ctrl+Y";enabled:!typing && !guard.visible;onActivated:win.history(true)}
    Shortcut {sequence:"Ctrl+C";enabled:!ed.busy && !typing && !guard.visible;onActivated:{
        if (win.selectedFx>=0) ed.archiveEffect(win.selectedFx)
        else if (win.clipSelection.length===1) {
            const id=win.clipSelection[0], i=ed.visualTracks.findIndex(v=>v.id===id)
            ed.copyClip(i>=0,i>=0?i:ed.audioTracks.findIndex(v=>v.id===id))
        }
    }}
    Shortcut {sequence:"Ctrl+V";enabled:!ed.busy && !typing && !guard.visible;onActivated:ed.pasteClip(ed.cursor)}
    FileDialog {id: pick; fileMode: FileDialog.OpenFiles; title: "Importer un média"; nameFilters: ["Tous les médias (*)", "Photos (*.jpg *.jpeg *.png *.heic *.heif *.avif *.webp *.tif *.bmp)", "Diaporamas et PDF (*.pdf *.pptx *.ppt *.pps *.ppsx *.odp)", "Audio (*.mp3 *.m4a *.aac *.wav *.ogg *.flac *.opus *.amr)", "Vidéo (*.mov *.mp4 *.m4v *.mkv *.webm *.avi *.3gp)", "Tous les fichiers (*)"]; onAccepted: win.importFiles(selectedFiles)}
    FileDialog {id: save; title: win.exportFull ? "Exporter le montage" : "Exporter la sélection"; fileMode: FileDialog.SaveFile; defaultSuffix: outputType.currentText; nameFilters: [outputType.currentText.toUpperCase()+" (*."+outputType.currentText+")"]; onAccepted:exportPanel.begin(selectedFile)}
    Shortcut {sequence: "Ctrl+O"; enabled: !ed.busy; onActivated: pick.open()}
    readonly property bool typing:activeFocusItem instanceof TextInput || activeFocusItem instanceof TextEdit
    Shortcut {sequence: win.prefs.playKey;enabled:!typing && !guard.visible; onActivated: win.sourceView?sourceMonitor.toggle():ed.toggle()}
    Shortcut {sequence: "I"; enabled:!typing && !guard.visible; onActivated: ed.mark(true)}
    Shortcut {sequence: "O"; enabled:!typing && !guard.visible; onActivated: ed.mark(false)}
    Shortcut {sequence: "Left"; enabled:!typing && !guard.visible; onActivated: ed.seek(ed.cursor-1)}
    Shortcut {sequence: "Right"; enabled:!typing && !guard.visible; onActivated: ed.seek(ed.cursor+1)}
    DropArea {anchors.fill: parent; onDropped: drop=>{if(drop.hasUrls) win.importFiles(drop.urls)}}
    ColumnLayout {
        anchors.fill: parent; anchors.margins: 14; spacing: 10
        RowLayout {
            id: headerRow
            visible:!win.immersive;Layout.fillWidth: true; Layout.preferredHeight: 44; spacing: 10
            Txt {text: "Logixel"; font.family: "Georgia"; font.pixelSize: 25}
            Rectangle {Layout.leftMargin: 7; width: 1; height: 22; color: "#545454"}
            Txt {text: "Montage"; color: win.soft}
            Action {text:win.fxPanel?"Médias":"Effets";objectName:"effectsTab";accent:win.fxPanel;onClicked:win.fxPanel=!win.fxPanel}
            Action {text:"Texte";enabled:!ed.busy;onClicked:captionDialog.open()}
            Action {text:ed.recording?"Arrêter la capture":"Capturer";enabled:!ed.busy||ed.recording;onClicked:ed.recording?ed.finishRecording():captureDialog.open()}
            Action {text:"Projet"; onClicked:projectMenu.popup()
                MotionMenu {id:projectMenu
                    MenuItem {text:"Marqueur à la tête de lecture… ("+win.prefs.markerKey+")";enabled:ed.count>0 && !ed.busy;onTriggered:win.editMarker(ed.cursor)}
                    MenuItem {text:"Modèle · Reportage";onTriggered:ed.applyTemplate(0)}
                    MenuItem {text:"Modèle · Chapitres";onTriggered:ed.applyTemplate(1)}
                    MenuItem {text:win.showProperties?"Masquer les propriétés":"Afficher les propriétés";onTriggered:win.showProperties=!win.showProperties}
                    MenuItem {text:"Apparence et interactions…";onTriggered:settings.open()}
                    MenuItem {text:"Mettre un projet à la corbeille…";onTriggered:trash.open()}
                    MenuItem {text:"Ouvrir un projet…"; onTriggered:projectOpen.open()}
                    MenuItem {text:"Enregistrer…"; enabled:!ed.busy; onTriggered:{projectSave.portable=false;projectSave.open()}}
                    MenuItem {text:"Copie transportable…"; enabled:!ed.busy; onTriggered:{projectSave.portable=true;projectSave.open()}}
                    MenuItem {text:"Récupérer une session…"; onTriggered:{projectOpen.currentFolder=ed.recoveryFolder();projectOpen.open()}}
                    MenuItem {text:"Annuler la modification"; onTriggered:win.history(false)}
                    MenuItem {text:"Rétablir"; onTriggered:win.history(true)}
                }
            }
            Item {Layout.fillWidth: true}
            Action {text: ed.masking && !ed.busy?"Détourage…":win.importing?"Annuler l’import":exportPanel.rendering?"Voir l’export":ed.busy?"Arrêter…":"Exporter le montage"; accent: true; enabled: (ed.count>0 && !ed.masking) || ed.busy; onClicked: { if (win.importing) win.cancelImport(0); else if (exportPanel.rendering) exportPanel.open(); else if (ed.busy) guard.request("Arrêter le traitement ?","cancel",()=>ed.cancel()); else { win.exportFull=true; save.open() } }}
        }
        RowLayout {
            id: upperPanels
            objectName: "upperPanels"
            Layout.fillWidth: true; Layout.fillHeight: true; spacing: 8
            Layout.minimumHeight: win.fxPanel ? Math.min(300,Math.max(210,win.height-408)) : 210
            Card {
                id:libraryPanel
                visible:!win.immersive
                Layout.preferredWidth:Math.min(win.width*.33,win.prefs.libraryWidth || Math.max(200,Math.min(260,win.width*.205)))
                Layout.fillHeight:true
                SideGrip {setting:"libraryWidth";panel:libraryPanel;x:parent.width}

                SoundShelf {
                    anchors.fill:parent;anchors.margins:9
                    visible:win.fxPanel && win.soundPanel
                    host:win;editor:ed;panel:workspace;scaleItem:ruler
                    onBack:win.soundPanel=false
                }
                ColumnLayout {
                    visible:win.fxPanel && !win.soundPanel
                    anchors.fill:parent;anchors.margins:10;spacing:6
                    RowLayout {
                        Cap {text:"Effets";Layout.fillWidth:true}
                        Button {text:win.fxGrid?"Liste":"Grille";implicitHeight:26;onClicked:win.fxGrid=!win.fxGrid}
                    }
                    Action {text:"Sons et bruitages";accent:true;Layout.fillWidth:true;onClicked:win.soundPanel=true}
                    TextField {id:fxSearch;implicitHeight:30;Layout.fillWidth:true;placeholderText:"Rechercher un effet"}
                    ComboBox {id:fxCategory;implicitHeight:30;Layout.fillWidth:true;model:["Tous les effets","Favoris","Récents","Photo et vidéo","Audio","Couleurs","Flous et masques","Intelligence artificielle","Transitions"]}
                    GridView {
                        clip:true;Layout.fillWidth:true;Layout.fillHeight:true
                        cellWidth:Math.floor(width/(win.fxGrid?2:1))
                        cellHeight:win.fxGrid?90:43
                        model:{
                            const category=fxCategory.currentIndex
                            const recent=JSON.parse(win.prefs.fxHistory), stars=JSON.parse(win.prefs.fxStars)
                            if (category===8) return win.transitions.filter(p=>win.fold(p[1]).includes(win.fold(fxSearch.text)))
                            const items=win.presets.filter((p,i)=>{
                                if (!win.fold(p[0]+" "+p[1]+" "+win.fxTags(p[0])).includes(win.fold(fxSearch.text))) return false
                                return [true,stars.includes(p[0]),recent.includes(p[0]),i<16,i>=16,i>=9 && i<16,["blur","pixel","green","cutout"].includes(p[0]),p[0]==="cutout"][category]
                            })
                            return category===2?items.sort((a,b)=>recent.indexOf(a[0])-recent.indexOf(b[0])):items
                        }
                        ScrollBar.vertical:ScrollBar {}
                        delegate:Column {
                            required property var modelData
                            required property int index
                            width:GridView.view.cellWidth-6
                            Rectangle {
                                width:parent.width;height:win.fxGrid?85:38;radius:5
                                color:fxDrag.containsMouse?"#39363a":"#262629"
                                Preview {
                                    id:demo
                                    x:3;y:4;width:win.fxGrid?parent.width-6:43;height:30
                                    visible:fxCategory.currentIndex!==8 && !win.audioFx(modelData[0]) && !["green","cutout"].includes(modelData[0])
                                    function refresh() {if (visible) effectThumbnail(ed,modelData[0],modelData[2])}
                                    Component.onCompleted:Qt.callLater(refresh)
                                    onVisibleChanged:if (visible) Qt.callLater(refresh)
                                    Timer {
                                        property real phase:0
                                        interval:75;repeat:true
                                        running:demo.visible && fxDrag.containsMouse && win.effects && win.prefs.hover && !ed.playing && !fxDrag.pressed
                                        onTriggered:{
                                            phase+=0.28
                                            demo.effectThumbnail(ed,modelData[0],Math.round(50-50*Math.cos(phase)))
                                        }
                                        onRunningChanged:if (!running) demo.refresh()
                                    }
                                }
                                Txt {x:win.fxGrid?4:demo.visible?51:7;width:parent.width-(win.fxGrid?8:demo.visible?118:74);y:win.fxGrid?34:9;text:modelData[1];elide:Text.ElideRight;font.pixelSize:win.fxGrid?11:13}
                                Cap {visible:win.fxGrid && !demo.visible;text:fxCategory.currentIndex===8?"Transition":win.audioFx(modelData[0])?"Audio":"Image";x:4;y:9}
                                Button {
                                    z:2;y:win.fxGrid?50:0;anchors.right:parent.right;anchors.rightMargin:35;width:28;height:win.fxGrid?32:38
                                    visible:fxCategory.currentIndex!==8
                                    property var stars:JSON.parse(win.prefs.fxStars)
                                    text:stars.includes(modelData[0])?"★":"☆"
                                    onClicked:win.prefs.fxStars=JSON.stringify(stars.includes(modelData[0])?stars.filter(v=>v!==modelData[0]):stars.concat([modelData[0]]))
                                }
                                MouseArea {
                                    id:fxDrag
                                    ToolTip.visible:containsMouse && !pressed
                                    ToolTip.delay:500
                                    ToolTip.text:modelData[1]+(fxCategory.currentIndex===8?" · Glisser sur une jonction":" · Glisser sur un clip")
                                    objectName:"fx-"+modelData[0]
                                    anchors.fill:parent;anchors.rightMargin:win.fxGrid?0:64;anchors.bottomMargin:win.fxGrid?34:0
                                    enabled:!ed.busy;hoverEnabled:true;preventStealing:true
                                    cursorShape:pressed?Qt.ClosedHandCursor:Qt.OpenHandCursor
                                    function destination(m) {
                                        const p=mapToItem(workspace,m.x,m.y), r=mapToItem(ruler,m.x,m.y)
                                        return p.y>=0 && p.y<workspace.height && r.x>=0 && r.x<=ruler.width
                                            ? win.snapped(win.viewStart+r.x*win.span/ruler.width,m.modifiers,0):-1
                                    }
                                    onPositionChanged:m=>{if(pressed) win.fxDrop=destination(m)}
                                    onCanceled:win.fxDrop=-1
                                    onReleased:m=>{
                                        const at=destination(m)
                                        win.fxDrop=-1
                                        if (at>=0) {
                                            const id=visualRows.clipAt(this,m.x,m.y,at) || audioRows.clipAt(this,m.x,m.y,at)
                                            win.placeFx(modelData,at,visualRows.laneAt(this,m.x,m.y),id)
                                        }
                                    }
                                }
                                Button {y:win.fxGrid?50:0;anchors.right:parent.right;width:34;height:win.fxGrid?32:38;text:"+";enabled:!ed.busy
                                    onClicked:win.placeFx(modelData,ed.cursor,win.activeLane,win.clipSelection[0] || "")}
                            }
                        }
                    }
                }
                ColumnLayout {visible:!win.fxPanel;anchors.fill: parent; anchors.margins: 10; spacing: 5
                    RowLayout {
                        Cap {text:"Médias";Layout.fillWidth:true}
                        Button {text:"Trier / filtrer";implicitHeight:26;onClicked:sortMenu.open()
                            MotionMenu {id:sortMenu
                                Repeater {model:["Tous","Vidéos","Images","Audio"]
                                    MenuItem {required property string modelData;text:modelData;checkable:true;checked:win.category===modelData;onTriggered:win.category=modelData}}
                                MenuSeparator {}
                                Repeater {model:["Ajout","Nom","Date","Durée"]
                                    MenuItem {required property int index;required property string modelData;text:modelData;checkable:true;checked:win.ordering===index;onTriggered:win.ordering=index}}
                            }
                        }
                    }
                    TextField {Layout.fillWidth:true;implicitHeight:32;placeholderText:"Rechercher · "+win.category;onTextChanged:win.query=text.toLowerCase()}
                    Action {text: "+   Importer"; Layout.fillWidth: true; onClicked: pick.open()}
                    Rectangle {Layout.fillWidth: true; height: 1; color: "#343438"}
                    Action { text: "+ À la tête de lecture"; Layout.fillWidth: true; enabled: win.chosen.length>0 && !ed.busy; onClicked: win.addChosen(ed.cursor) }
                    GridView {
                        id: shelf
                        displaced:Transition {NumberAnimation {properties:"x,y";duration:win.motionTime;easing.type:Easing.OutCubic}}
                        objectName: "mediaShelf"
                        Layout.fillWidth: true; Layout.fillHeight: true
                        model: {
                            const items=win.importQueue.concat(win.failures)
                            const assets=ed.library.filter(a=>(win.category==="Tous" || a.kind===win.category) && a.name.toLowerCase().includes(win.query))
                            if (win.ordering===1) assets.sort((a,b)=>a.name.localeCompare(b.name))
                            if (win.ordering===2) assets.sort((a,b)=>b.date-a.date)
                            if (win.ordering===3) assets.sort((a,b)=>b.frames-a.frames)
                            for (const asset of assets) {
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
                            id:tile
                            required property var modelData
                            required property int index
                            property int usages:ed.uses(modelData.url)
                            property real completion:1
                            Connections {
                                target:win
                                function onClipsChanged() {tile.usages=ed.uses(tile.modelData.url)}
                                function onImported(url) {
                                    if (win.waves && !tile.waiting && tile.modelData.gray && tile.modelData.url.toString()===url)
                                        finishWave.restart()
                                }
                            }
                            NumberAnimation on completion {
                                id:finishWave;running:false;from:0;to:1;duration:240;easing.type:Easing.OutCubic
                            }
                            readonly property bool waiting:!!modelData.waiting
                            readonly property bool loading:waiting && !modelData.failed && index===0 && win.importing
                            property url preview:""
                            property bool missing:!waiting && !ed.available(modelData.url)
                            width:shelf.cellWidth-4; height:84
                            Rectangle {
                                width:parent.width;height:56;radius:5;color:"#28282b";clip:true
                                scale:tileMouse.containsMouse && win.effects?1.025:1
                                Behavior on scale {NumberAnimation {duration:win.motionTime}}
                                Image {
                                    anchors.fill:parent;asynchronous:true;cache:!tile.preview.toString()
                                    source:tile.loading?ed.importGray:tile.waiting?"":tile.completion<1?modelData.gray:tile.preview.toString() || modelData.wave || modelData.image
                                    onStatusChanged:if(status===Image.Ready && win.effects && !tile.preview.toString() && tile.completion===1) reveal.restart()
                                    NumberAnimation on opacity {id:reveal;running:false;from:0.3;to:1;duration:180}
                                    fillMode:tile.loading?Image.Stretch:Image.PreserveAspectFit
                                }
                                Liquid {
                                    anchors.fill:parent
                                    visible:tile.loading || tile.completion<1
                                    artwork:tile.loading?ed.importImage:tile.completion<1?modelData.image:""
                                    fraction:tile.loading?ed.progress:tile.completion
                                    animate:win.waves
                                    amplitude:win.prefs.intensity/100
                                    tint:"#906ba99d"
                                }
                                Txt {
                                    anchors.centerIn:parent;font.pixelSize:11
                                    visible:tile.missing || tile.waiting || (modelData.kind==="Audio" && !modelData.wave)
                                    text:tile.missing?"Introuvable":modelData.failed?"Réessayer":tile.loading?(ed.progress<0?(ed.preparing?"Préparation…":"Analyse…"):Math.floor(ed.progress*100)+" %"):tile.waiting?"En attente":"Audio"
                                }
                            }
                            Txt { y:71;width:parent.width;color:win.soft;font.pixelSize:10
                                text:tile.waiting?"":(modelData.frames?win.tc(modelData.frames):"")+(tile.usages?" · ×"+tile.usages:"")
                            }
                            Timer {
                                id:hoverDelay; interval:150
                                onTriggered:if (tileMouse.containsMouse && !tileMouse.pressed && modelData.kind==="Vidéos")
                                    ed.hoverPreview(modelData.url,Math.floor(tileMouse.mouseX/tile.width*(modelData.frames-1)))
                            }
                            Connections {
                                target:ed
                                function onPreviewReady(url,frame,image) {
                                    if (tileMouse.containsMouse && url.toString()===modelData.url.toString()) tile.preview=image
                                }
                            }
                            Txt { y: 58; width: parent.width; text:(win.chosen.length>1 && win.rank(modelData)>=0?(win.rank(modelData)+1)+". ":"")+modelData.name; font.pixelSize: 12 }
                            Rectangle {
                                anchors.fill: parent; color: "transparent"
                                border.width: win.rank(modelData)>=0 ? 2 : 0
                                border.color: win.ink
                            }
                            MouseArea {
                                id:tileMouse
                                anchors.fill:parent;enabled:!tile.waiting && !ed.busy;preventStealing:true;hoverEnabled:true
                                acceptedButtons:Qt.LeftButton | Qt.RightButton
                                onExited:{hoverDelay.stop();tile.preview=""}
                                MotionMenu {
                                    id:assetMenu
                                    MenuItem {text:"Retrouver le fichier…";visible:tile.missing
                                        onTriggered:{findAsset.missing=modelData.url;findAsset.open()}}
                                    MenuItem {text:"Retirer de la bibliothèque…";onTriggered:win.removeFromLibrary(modelData)}
                                }
                                property bool dragging: false
                                property point initial
                                function destination(mouse) {
                                    const point=mapToItem(workspace,mouse.x,mouse.y)
                                    const rulerPoint=mapToItem(ruler,mouse.x,mouse.y)
                                    return point.y>=0 && point.y<workspace.height && rulerPoint.x>=0 && rulerPoint.x<=ruler.width
                                         ? win.snapped(win.viewStart+rulerPoint.x*win.span/ruler.width,mouse.modifiers) : -1
                                }
                                onPressed: mouse=>{
                                    tile.missing=!ed.available(modelData.url)
                                    initial=Qt.point(mouse.x,mouse.y); dragging=false
                                    const current=win.chosen
                                    const found=win.rank(modelData)>=0
                                    if (mouse.modifiers & Qt.ControlModifier)
                                        win.chosen=found ? current.filter(m=>win.assetKey(m)!==win.assetKey(modelData)) : current.concat([modelData])
                                    else if (!found || current.length===1) win.chosen=[modelData]
                                }
                                onPositionChanged: mouse=>{
                                    if (!pressed) {
                                        if (win.prefs.hover && !win.prefs.economy && !hoverDelay.running) hoverDelay.start()
                                        return
                                    }
                                    if (Math.abs(mouse.x-initial.x)+Math.abs(mouse.y-initial.y)>6) dragging=true
                                    if (dragging) {
                                        win.bypass=!!(mouse.modifiers & Qt.AltModifier)
                                        win.dragY=mapToItem(visualRows,mouse.x,mouse.y).y
                                        win.dragX=mapToItem(ruler,mouse.x,mouse.y).x
                                        win.hoverLane=visualRows.laneAt(this,mouse.x,mouse.y)
                                        win.hoverFrame=destination(mouse)
                                    }
                                }
                                onReleased: mouse=>{
                                    if (mouse.button===Qt.RightButton || tile.missing) {assetMenu.popup();win.hoverFrame=-1;return}
                                    const frame=destination(mouse)
                                    if (dragging && frame>=0) win.addChosen(frame,visualRows.laneAt(this,mouse.x,mouse.y))
                                    else if (!dragging && !(mouse.modifiers & Qt.ControlModifier))
                                        {win.sourceView=ed.previewAsset(modelData.url,sourceMonitor); if(modelData.page!==undefined) sourceMonitor.seek(modelData.page*150)}
                                    win.hoverFrame=-1
                                }
                                onCanceled: win.hoverFrame=-1
                            }
                            Button {
                                visible:tile.waiting && !!modelData.failed
                                width:parent.width;height:50;text:"Réessayer"
                                ToolTip.visible:hovered;ToolTip.text:modelData.details||""
                                onClicked:{
                                    const url=modelData.url
                                    win.failures=win.failures.filter(f=>f.url.toString()!==url.toString())
                                    win.importFiles([url])
                                }
                            }
                            Button {
                                anchors.right:parent.right;width:24;height:24
                                visible:tile.waiting || tileMouse.containsMouse || hovered
                                text:tile.waiting?"×":"+"
                                onClicked:{
                                    if (modelData.failed) {const url=modelData.url.toString();win.failures=win.failures.filter(f=>f.url.toString()!==url)}
                                    else if (tile.waiting) win.cancelImport(tile.index)
                                    else {win.chosen=[modelData];win.addChosen(ed.cursor)}
                                }
                            }
                        }
                    }
                    Action {visible:win.chosen.length===1;enabled:!ed.busy;text:"Traiter une copie…";onClicked:{
                        studio.sourceFile=win.chosen[0].url
                        kind.currentIndex=win.chosen[0].kind==="Audio"?1:0
                        recipe.currentIndex=0;studio.open()
                    }}
                    Action {visible:win.chosen.length===1 && !!win.chosen[0].motion;text:"Extraire la séquence animée…";onClicked:motionFile.open()}
                    Action {visible:win.chosen.length===1 && !!win.chosen[0].pages;text:win.expandedDoc===win.chosen[0]?.url.toString()?"Masquer les pages":"Afficher les pages";onClicked:win.expandedDoc=win.expandedDoc===win.chosen[0].url.toString()?"":win.chosen[0].url.toString()}
                    Action {visible:win.chosen.length===1 && /\.(pptx?|ppsx?)$/i.test(win.chosen[0].url.toString());enabled:!ed.busy;text:"Version animée…";onClicked:{derived.animated=true;derived.open()}}
                    Action {visible:win.chosen.length===1 && win.chosen[0].image.toString()!=="";enabled:!ed.busy;text:"Détourer…";onClicked:{derived.animated=false;derived.open()}}
                    Action {visible:win.chosen.length===1 && win.chosen[0].image.toString()!=="";enabled:!ed.busy;text:"Vitesse et couleur…";onClicked:variantDialog.open()}
                }
            }
            Card {Layout.fillWidth: true; Layout.fillHeight: true
                SideGrip {visible:propertiesPanel.visible;setting:"inspectorWidth";panel:propertiesPanel;x:parent.width;sign:-1}
                ColumnLayout {anchors.fill: parent; anchors.margins: 12; spacing: 8
                    Cap {text: win.sourceView?"Aperçu du média":"Aperçu du montage"}
                    Rectangle {Layout.fillWidth: true; Layout.fillHeight: true; color: "#161616"; radius: 4; clip: true
                        Preview {id: ed; autosaveSeconds:win.prefs.autosaveSeconds;previewPercent:win.prefs.previewPercent; objectName: "editor"; anchors.fill: parent}
                        MouseArea {
                            z:20;anchors.fill:parent;visible:win.pickingColor
                            cursorShape:Qt.CrossCursor
                            acceptedButtons:Qt.LeftButton|Qt.RightButton
                            onClicked:m=>{
                                win.pickingColor=false
                                const color=ed.sampleColor(m.x,m.y)
                                if (m.button===Qt.LeftButton && color && ed.effects[win.selectedFx]?.type==="green")
                                    ed.configureEffect(win.selectedFx,{color:color})
                            }
                        }
                        Rectangle {anchors.fill:parent;color:"#161616";visible:win.sourceView}
                        Preview {id:sourceMonitor;anchors.fill:parent;visible:win.sourceView}
                        MouseArea {
                            anchors.fill: parent
                            enabled: ed.count > 0 && !ed.busy && !win.sourceView
                            onDoubleClicked: ed.splitPreview()
                        }
                        Item {
                            id:maskArea
                            z:12
                            readonly property var target:ed.visualTracks.find(c=>c.id===fxControls.fx.owner)
                            readonly property real aspect:target?.aspect || 1
                            readonly property real frameWidth:Math.min(parent.width,parent.height*720/406)
                            readonly property real frameHeight:frameWidth*406/720
                            readonly property real crop:(target?.crop||0)/100
                            readonly property real factor:(target?.size||100)/100/Math.max(.1,1-crop)
                            width:Math.min(frameWidth,frameHeight*aspect)*factor
                            height:width/aspect
                            x:(parent.width-width)/2+frameWidth*((target?.x??.5)-.5)
                            y:(parent.height-height)/2+frameHeight*((target?.y??.5)-.5)
                            rotation:target?.rotation||0
                            visible:!ed.playing && !win.sourceView && !!target && !!fxControls.fx.mask && !fxControls.fx.disabled &&
                                ed.cursor>=fxControls.fx.at && ed.cursor<fxControls.fx.at+fxControls.fx.length
                            Rectangle {
                                id:maskOutline
                                property real cx:fxControls.centerX
                                property real cy:fxControls.centerY
                                property real diameter:fxControls.diameter
                                width:parent.width*diameter/100;height:parent.height*diameter/100
                                x:parent.width*cx/100-width/2;y:parent.height*cy/100-height/2
                                color:"transparent";border.width:1;border.color:win.mint
                                radius:fxControls.fx.mask==="ellipse"?Math.min(width,height)/2:0
                                MouseArea {
                                    anchors.fill:parent;cursorShape:Qt.SizeAllCursor;enabled:!ed.busy
                                    property point start
                                    onPressed:m=>{start=Qt.point(m.x-width/2,m.y-height/2)}
                                    onPositionChanged:m=>{
                                        if (!pressed) return
                                        const p=mapToItem(maskArea,m.x,m.y)
                                        maskOutline.cx=Math.max(0,Math.min(100,(p.x-start.x)*100/maskArea.width))
                                        maskOutline.cy=Math.max(0,Math.min(100,(p.y-start.y)*100/maskArea.height))
                                    }
                                    onReleased:{
                                        fxControls.placeMask(maskOutline.cx,maskOutline.cy)
                                        maskOutline.cx=Qt.binding(()=>fxControls.centerX)
                                        maskOutline.cy=Qt.binding(()=>fxControls.centerY)
                                    }
                                    onCanceled:{
                                        maskOutline.cx=Qt.binding(()=>fxControls.centerX)
                                        maskOutline.cy=Qt.binding(()=>fxControls.centerY)
                                    }
                                }
                                Rectangle {
                                    width:13;height:13;radius:6;color:win.mint
                                    x:parent.width-6;y:parent.height/2-6
                                    MouseArea {
                                        anchors.fill:parent;cursorShape:Qt.SizeHorCursor;enabled:!ed.busy
                                        onPositionChanged:m=>{
                                            if (!pressed) return
                                            const p=mapToItem(maskArea,m.x,m.y)
                                            maskOutline.diameter=Math.max(2,Math.min(100,2*(100*p.x/maskArea.width-maskOutline.cx)))
                                        }
                                        onReleased:{
                                            fxControls.sizeMask(maskOutline.diameter)
                                            maskOutline.diameter=Qt.binding(()=>fxControls.diameter)
                                        }
                                        onCanceled:maskOutline.diameter=Qt.binding(()=>fxControls.diameter)
                                    }
                                }
                            }
                        }
                        Item {
                            id:canvasBounds
                            Rectangle {visible:moveHandle.pressed && handles.tx===0.5;anchors.horizontalCenter:parent.horizontalCenter;width:1;height:parent.height;color:win.mint}
                            Rectangle {visible:moveHandle.pressed && handles.ty===0.5;anchors.verticalCenter:parent.verticalCenter;height:1;width:parent.width;color:win.mint}
                            anchors.centerIn:parent
                            width:Math.min(parent.width,parent.height*720/406);height:width*406/720
                            enabled:!ed.busy
                            property var selectedClip:ed.visualTracks[win.activeVisual]
                            visible:!win.sourceView && !!selectedClip && ed.cursor>=selectedClip.offset && ed.cursor<selectedClip.offset+selectedClip.frames
                            Rectangle {
                                id:handles
                                opacity:canvasBounds.visible?1:0
                                Behavior on opacity {NumberAnimation {duration:win.motionTime}}
                                property real cx:canvasBounds.selectedClip?canvasBounds.selectedClip.x:0.5
                                property real cy:canvasBounds.selectedClip?canvasBounds.selectedClip.y:0.5
                                property real factor:canvasBounds.selectedClip?canvasBounds.selectedClip.size:100
                                property real liveSize:factor
                                property bool resizing:false
                                property real cropShade:0
                                property real angle:canvasBounds.selectedClip?canvasBounds.selectedClip.rotation:0
                                function align(value,span) {return Math.abs(value-0.5)*span<6?0.5:value}
                                property real tx:align(cx+(moveHandle.pressed?(moveHandle.current.x-moveHandle.initial.x)/parent.width:0),parent.width)
                                property real ty:align(cy+(moveHandle.pressed?(moveHandle.current.y-moveHandle.initial.y)/parent.height:0),parent.height)
                                x:tx*parent.width-width/2;y:ty*parent.height-height/2
                                width:canvasBounds.selectedClip?Math.min(parent.width,parent.height*canvasBounds.selectedClip.aspect)*(resizing?liveSize:factor)/100:0
                                height:canvasBounds.selectedClip?width/canvasBounds.selectedClip.aspect:0
                                rotation:angle;color:"transparent";border.width:1;border.color:"white"
                                Rectangle {
                                    visible:handles.cropShade>0
                                    anchors.fill:parent
                                    color:"transparent"
                                    border.color:"#80000000"
                                    border.width:Math.min(width,height)*handles.cropShade/200
                                }
                                function commit(cx1,cy1,size1,rotation1,crop1) {
                                    if (canvasBounds.selectedClip) ed.transformClip(win.activeVisual,cx1,cy1,size1,rotation1,canvasBounds.selectedClip.opacity,crop1)
                                }
                                MouseArea {
                                    id:moveHandle
                                    anchors.fill:parent;cursorShape:Qt.SizeAllCursor;property point initial
                                    property point current
                                    onPositionChanged:m=>{
                                        if (!pressed || !canvasBounds.selectedClip) return
                                        current=mapToItem(canvasBounds,m.x,m.y)
                                        ed.previewTransform(win.activeVisual,handles.tx,handles.ty,handles.factor,handles.angle,canvasBounds.selectedClip.crop)
                                    }
                                    onCanceled:ed.seek(ed.cursor)
                                    onPressed:m=>{initial=mapToItem(canvasBounds,m.x,m.y);current=initial}
                                    onReleased:m=>{
                                        const p=mapToItem(canvasBounds,m.x,m.y),dx=p.x-initial.x,dy=p.y-initial.y
                                        if (Math.abs(dx)+Math.abs(dy)>2) handles.commit(handles.align(handles.cx+dx/canvasBounds.width,canvasBounds.width),handles.align(handles.cy+dy/canvasBounds.height,canvasBounds.height),handles.factor,handles.angle,canvasBounds.selectedClip.crop)
                                        else if (!ed.playing) ed.seek(ed.cursor)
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
                                            property real liveAngle:0
                                            onPressed:m=>{
                                                startPoint=mapToItem(canvasBounds,m.x,m.y)
                                                liveAngle=handles.angle
                                            }
                                            onPositionChanged:m=>{
                                                if (!pressed || !canvasBounds.selectedClip) return
                                                const p=mapToItem(canvasBounds,m.x,m.y)
                                                const x=handles.cx*canvasBounds.width,y=handles.cy*canvasBounds.height
                                                const l=canvasBounds.selectedClip
                                                const ratio=Math.hypot(p.x-x,p.y-y)/Math.max(1,Math.hypot(startPoint.x-x,startPoint.y-y))
                                                liveAngle=handles.angle+(Math.atan2(p.y-y,p.x-x)-Math.atan2(startPoint.y-y,startPoint.x-x))*180/Math.PI
                                                handles.liveSize=Math.max(10,Math.min(100,Math.round(l.size*ratio)))
                                                handles.resizing=index===0
                                                handles.cropShade=index===2?Math.max(0,Math.min(90,l.crop+(1-ratio)*100)):0
                                                ed.previewTransform(win.activeVisual,l.x,l.y,index===0?handles.liveSize:l.size,index===1?Math.round(liveAngle):l.rotation,index===2?Math.round(handles.cropShade):l.crop)
                                            }
                                            onCanceled:{
                                                handles.resizing=false
                                                handles.cropShade=0
                                                ed.seek(ed.cursor)
                                            }
                                            Label {visible:parent.pressed && index===1;y:20;text:Math.round(parent.liveAngle)+"°";background:Rectangle{color:"#19191b"}}
                                            onReleased:m=>{
                                                const p=mapToItem(canvasBounds,m.x,m.y),l=canvasBounds.selectedClip
                                                handles.resizing=false;handles.cropShade=0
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
                        Action {text: (win.sourceView?sourceMonitor.playing:ed.playing)?"Ⅱ   Pause":"▶   Lecture"; enabled: win.sourceView||ed.count>0; onClicked: win.sourceView?sourceMonitor.toggle():ed.toggle()}
                        Action {text:win.immersive?"Quitter le plein écran":"⛶";implicitWidth:win.immersive?170:36;onClicked:win.fullscreen();ToolTip.visible:hovered;ToolTip.text:"Plein écran · F11"}
                        Action {visible:win.sourceView;text:"Montage";onClicked:win.showTimeline()}
                        Item {Layout.fillWidth:true}
                        Column {
                            visible:win.width>1000;spacing:3
                            Repeater {
                                model:2
                                Rectangle {
                                    required property int index
                                    property var monitor:win.sourceView?sourceMonitor:ed
                                    property real peak:index?monitor.rightPeak:monitor.leftPeak
                                    width:68;height:5;color:"#343438";radius:2
                                    Rectangle {width:parent.width*Math.min(1,parent.peak);height:5;color:parent.peak>=1?"#e95e62":parent.peak>.83?"#ebc376":"#6ba99d"}
                                }
                            }
                        }
                        Txt {text: win.tc(win.sourceView?sourceMonitor.cursor:ed.cursor); font.family: "Consolas"; color: win.mint}
                    }
                }
            }
            Card {
                property real expansion:win.showProperties?1:0
                Behavior on expansion {NumberAnimation {duration:win.effects?210:0;easing.type:Easing.OutCubic}}
                visible:!win.immersive && expansion>0
                clip:true
                id:propertiesPanel
                Layout.preferredWidth:expansion*Math.min(win.width*.33,Math.max(230,win.prefs.inspectorWidth || Math.min(290,win.width*.23)))
                Layout.fillHeight:true
                ScrollView {
                    id: inspector
                    anchors.fill: parent
                    anchors.margins: 12
                    clip: true
                    contentWidth: availableWidth
                    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                    ColumnLayout {
                        width: Math.max(0,inspector.availableWidth-10)
                        spacing: 6
                    EffectInspector {
                        id:fxControls
                        Layout.minimumWidth:0;Layout.preferredWidth:160
                        visible:win.selectedFx>=0
                        Layout.fillWidth:true;host:win;editor:ed
                    }
                    Cap {text: "Propriétés"}
                    Txt {text: "Source"; font.weight: Font.DemiBold}
                    Txt {text: ed.description||"—"; color: win.soft; Layout.fillWidth: true; wrapMode: Text.Wrap
                        TimelineArea {
                            anchors.fill: parent; acceptedButtons: Qt.NoButton
                            hint: ed.description==="Montage multipiste"
                                ? "Superposez vos médias en glissant leurs vignettes sur différentes pistes.\nGlissez un clip pour le déplacer. Double-cliquez pour le couper.\n"+win.trackHelp : ""
                        }
                    }
                    Rectangle {Layout.fillWidth: true; height: 1; color: "#343438"}
                    Txt {text: "Export"; font.weight: Font.DemiBold}
                    ComboBox {id:outputType; model:["mp4","gif","wav"]; Layout.fillWidth:true}
                    ComboBox {id:hdrProfile;visible:outputType.currentText==="mp4";model:["SDR · H.264","HDR PQ · AV1 10 bits"];Layout.fillWidth:true}
                    ComboBox {visible:outputType.currentText!=="wav";model:["16:9","9:16","1:1","Personnalisé"]; currentIndex:3
                        onActivated:i=>{if(i<3){outW.value=i===0?1920:1080;outH.value=i===1?1920:1080}}}
                    GridLayout {
                        Layout.fillWidth:true
                        columns:inspector.availableWidth<198?1:2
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
        Card {
            id: workspace
            // Shift-drag selects intersecting clips on all visible lanes.
            DragHandler {
                id:marquee
                target:null;acceptedModifiers:Qt.ShiftModifier
                grabPermissions:PointerHandler.CanTakeOverFromAnything
                onActiveChanged:if (!active && selectionRect.width>3) {
                    const ids=[]
                    for (const list of [visualRows,audioRows]) {
                        for (let i=0;i<list.count;i++) {
                            const lane=list.itemAtIndex(i)
                            if (!lane) continue
                            const p=lane.mapToItem(workspace,0,0)
                            const top=list.mapToItem(workspace,0,0).y
                            if (Math.max(p.y,top,selectionRect.y)>=Math.min(p.y+lane.height,top+list.height,selectionRect.y+selectionRect.height)) continue
                            for(const c of lane.modelData.clips) {
                                const left=p.x+(c.offset-win.viewStart)*list.width/win.span
                                if(left<selectionRect.x+selectionRect.width && left+c.frames*list.width/win.span>selectionRect.x) ids.push(c.id)
                            }
                        }
                    }
                    win.clipSelection=ids
                }
            }
            Rectangle {
                id:selectionRect;z:20;visible:marquee.active
                x:Math.min(marquee.centroid.pressPosition.x,marquee.centroid.position.x)
                y:Math.min(marquee.centroid.pressPosition.y,marquee.centroid.position.y)
                width:Math.abs(marquee.translation.x);height:Math.abs(marquee.translation.y)
                color:"#304fbfae";border.color:win.mint
            }
            objectName: "workspace"
            visible: !win.immersive
            Layout.fillWidth: true
            readonly property int autoHeight: (ed.baseFrames || !ed.count ? 208 : 148) + audioRows.visibleHeight + visualRows.visibleHeight + Math.min(3,ed.effects.length)*32
            readonly property int minPanel: 155 + (ed.effects.length?37:0) + (visualRows.count ? 37 : 0) + (audioRows.count ? 37 : 0)
                                            + (ed.baseFrames ? 30 : 0) + (ed.linkedAudio ? 35 : 0)
            readonly property int maxPanel: parent.height - headerRow.height - statusLine.height - 3*parent.spacing - upperPanels.Layout.minimumHeight
            function bounded(h) { return Math.min(maxPanel,Math.max(minPanel,Math.round(h))) }
            Layout.preferredHeight: bounded(divider.requested || win.prefs.timelineHeight || autoHeight)
            MouseArea {
                id: divider
                objectName: "timelineDivider"
                anchors.bottom: parent.top
                width: parent.width
                height: 10
                hoverEnabled: true
                cursorShape: Qt.SizeVerCursor
                property real originY
                property real initialHeight
                property int requested: 0
                onPressed: mouse => {
                    originY = mapToItem(win.contentItem,mouse.x,mouse.y).y
                    initialHeight = workspace.height
                }
                onPositionChanged: mouse => {
                    if (pressed) requested = workspace.bounded(initialHeight + originY - mapToItem(win.contentItem,mouse.x,mouse.y).y)
                }
                onReleased: {
                    if (requested) win.prefs.timelineHeight = requested
                    requested = 0
                }
                onCanceled: requested = 0
                onDoubleClicked: {
                    requested = 0
                    win.prefs.timelineHeight = 0
                }
                ToolTip.visible: containsMouse && !pressed
                ToolTip.delay:500
                ToolTip.text: "Glisser pour redimensionner le montage · Double-clic pour rétablir la hauteur automatique"
                Rectangle {
                    anchors.centerIn: parent
                    width: 68; height: 4; radius: 2
                    color: divider.pressed || divider.containsMouse ? win.mint : "#68686e"
                }
            }
            Rectangle {
                visible:win.fxDrop>=0;z:6;color:win.mint;width:2
                x:14+(win.fxDrop-win.viewStart)*ruler.width/win.span
                y:48;height:parent.height-72
                Label {text:win.tc(Math.max(0,win.fxDrop));color:"#101011";padding:4;background:Rectangle{color:win.mint}}
            }
            WheelHandler {
                acceptedModifiers:Qt.ControlModifier
                onWheel:event=>win.changeZoom(event.angleDelta.y>0?1.25:0.8,Math.min(1,Math.max(0,(point.position.x-14)/ruler.width)))
            }
            Rectangle {
                visible:(win.movingClip || win.hoverFrame>=0) && win.snapFrame>=0
                x:ruler.parent.x+ruler.x+ruler.width*(win.snapFrame-win.viewStart)/win.span
                width:2;y:54;height:parent.height-86;color:"#d8c9ac";z:4
                NumberAnimation on width {id:snapPulse;running:false;from:6;to:2;duration:170;easing.type:Easing.OutCubic}
            }
            Rectangle {
                x:ruler.parent.x+ruler.x+ruler.width*(win.cutFrame-win.viewStart)/win.span
                width:4;y:54;height:parent.height-86;color:"#fff4d8";z:4;opacity:0
                NumberAnimation on opacity {id:cutPulse;running:false;from:1;to:0;duration:260;easing.type:Easing.OutCubic}
            }
            Rectangle {
                visible:ed.count>0 && ed.cursor>=win.viewStart && ed.cursor<win.viewStart+win.span
                x:ruler.parent.x+ruler.x+ruler.width*(ed.cursor-win.viewStart)/win.span
                y:ruler.parent.y+ruler.y
                width:2; height:(audioRows.visible?audioRows.y+audioRows.height:track.y+track.height)-ruler.y
                color:win.ink; z:3
            }
            ColumnLayout {anchors.fill: parent; anchors.margins: 14; spacing: 7
                RowLayout {Layout.fillWidth: true; Cap {text:win.hoverFrame>=0 ? "Piste "+win.hoverLane+" · "+win.tc(win.hoverFrame) : "Montage"} Item {Layout.fillWidth:true}
                    Action {text:"Supprimer l’effet…";visible:win.selectedFx>=0;onClicked:win.removeFx(win.selectedFx)}
                    Action {objectName:"deleteSelection";text:(win.width<1024?"Suppr":"Supprimer…")+(win.clipSelection.length>1 ? " ("+win.clipSelection.length+")" : "");visible:win.clipSelection.length>0;enabled:!ed.busy;onClicked:win.deleteClips(win.clipSelection)}
                    Action {text:"−";implicitWidth:32;onClicked:win.changeZoom(0.5)}
                    Action {text:"+";implicitWidth:32;onClicked:win.changeZoom(2)}
                    Action {text:win.magnetic?"Aimant actif":"Aimant inactif";onClicked:prefs.magnet=!prefs.magnet}
                    Action {text:win.width<1024?"Exporter I–O":"Exporter la sélection"; enabled: ed.count>0 && !ed.busy; onClicked: { win.exportFull=false; save.open() } }
                    Action {text:win.width<1024?"I":"Entrée  [I]"; enabled: ed.count>0 && !ed.busy; onClicked: ed.mark(true)}
                    Action {text:win.width<1024?"O":"Sortie  [O]"; enabled: ed.count>0 && !ed.busy; onClicked: ed.mark(false)}
                }
                Item {
                    Rectangle {
                        visible:win.hoverFrame>=0
                        x:(win.hoverFrame-win.viewStart)*parent.width/win.span
                        width:Math.max(3,Math.min(parent.width-x,win.chosen.reduce((n,a)=>n+(a.frames||0),0)*parent.width/win.span))
                        height:parent.height;color:"#554e756b";border.color:win.mint;z:2
                    }
                    id: ruler
                    Repeater {
                        model:ed.markers
                        delegate:Rectangle {
                            required property var modelData
                            x:(modelData.frame-win.viewStart)*ruler.width/win.span-5
                            visible:x>=-5 && x<ruler.width-5
                            width:11;height:13;radius:2;color:win.mint;z:4
                            MouseArea {
                                anchors.fill:parent;hoverEnabled:true
                                onClicked:ed.seek(modelData.frame)
                                onDoubleClicked:win.editMarker(modelData.frame)
                                ToolTip.visible:containsMouse;ToolTip.delay:500
                                ToolTip.text:modelData.label+" · Double-clic pour modifier"
                            }
                        }
                    }
                    onWidthChanged:win.hoverFrame=-1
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
                    TimelineArea {
                        anchors.fill: parent
                        hint: "Cliquez ou glissez pour déplacer la tête de lecture.\nI et O : définir le début et la fin à exporter.\n"+win.prefs.markerKey+" : poser un marqueur."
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
                ListView {
                    id:fxRows
                    objectName:"effectRows"
                    model:ed.effects
                    visible:count>0;clip:true
                    Layout.fillWidth:true;Layout.fillHeight:true
                    Layout.minimumHeight:30
                    Layout.preferredHeight:Math.min(count,3)*32;Layout.maximumHeight:Math.min(count,6)*32
                    ScrollBar.vertical:ScrollBar {}
                    delegate:Item {
                        required property var modelData
                        required property int index
                        id:fxRow
                        width:fxRows.width;height:32
                        readonly property var fx:modelData
                        Rectangle {
                            id:block
                            x:(move.at-win.viewStart)*fxRow.width/win.span
                            width:Math.max(6,move.len*fxRow.width/win.span)
                            height:29;radius:4;clip:true
                            opacity:fxRow.fx.disabled?0.45:1
                            color:win.audioFx(fxRow.fx.type)?"#21554f":"#574366"
                            border.color:win.selectedFx===fxRow.index || move.containsMouse?win.mint:"transparent"
                            Txt {anchors.fill:parent;anchors.leftMargin:10;verticalAlignment:Text.AlignVCenter
                                text:"Fx · "+(fxRow.fx.title || win.fxName(fxRow.fx.type))+(fxRow.fx.owner?" · Clip":win.audioFx(fxRow.fx.type)?" · Mix":" · Piste "+fxRow.fx.lane)}
                            MouseArea {
                                id:move
                                anchors.fill:parent;hoverEnabled:true;preventStealing:true
                                acceptedButtons:Qt.LeftButton|Qt.RightButton
                                enabled:!ed.busy
                                property int at:fxRow.fx.at
                                property int len:fxRow.fx.length
                                property real origin
                                property int mode:0
                                property bool moved:false
                                function edge(x) {const w=Math.min(9,width/4);return x<w?-1:x>width-w?1:0}
                                cursorShape:edge(mouseX)?Qt.SizeHorCursor:Qt.OpenHandCursor
                                onPressed:m=>{
                                    win.selectFx(fxRow.index)
                                    origin=mapToItem(fxRow,m.x,0).x;mode=edge(m.x);moved=false
                                    if (m.button===Qt.RightButton) fxMenu.popup()
                                }
                                onPositionChanged:m=>{
                                    if (fxRow.fx.locked || !(pressedButtons & Qt.LeftButton)) return
                                    const delta=mapToItem(fxRow,m.x,0).x-origin
                                    if (!moved && Math.abs(delta)<3) return
                                    moved=true
                                    const f=fxRow.fx, end=f.at+f.length
                                    const dest=win.snapped((mode===1?end:f.at)+delta*win.span/fxRow.width,m.modifiers,mode?0:f.length)
                                    if (mode===1) len=Math.max(1,Math.min(ed.count,dest)-at)
                                    else if (mode===-1) {at=Math.min(end-1,dest);len=end-at}
                                    else at=Math.max(0,Math.min(ed.count-1,dest))
                                }
                                onCanceled:{at=fxRow.fx.at;len=fxRow.fx.length}
                                onReleased:m=>{
                                    if (m.button!==Qt.LeftButton) return
                                    const f=fxRow.fx
                                    if (!moved) {win.showTimeline();ed.seek(Math.round(win.viewStart+mapToItem(fxRow,m.x,0).x*win.span/fxRow.width));return}
                                    let lane=f.lane
                                    const y=mapToItem(visualRows,m.x,m.y).y
                                    if (!mode && !win.audioFx(f.type) && y>=0 && y<visualRows.height) lane=visualRows.laneAt(this,m.x,m.y)
                                    if (at!==f.at || len!==f.length || lane!==f.lane)
                                        ed.editEffect(fxRow.index,f.type,at,len,lane,f.amount)
                                }
                                onDoubleClicked:m=>{
                                    if (!fxRow.fx.locked && m.button===Qt.LeftButton) ed.splitEffect(fxRow.index,Math.round(win.viewStart+mapToItem(fxRow,m.x,0).x*win.span/fxRow.width))
                                }
                                ToolTip.visible:containsMouse && !pressed && !fxMenu.visible
                                ToolTip.delay:500
                                ToolTip.text:win.fxName(fxRow.fx.type)+" · Double-clic pour scinder · Clic droit pour régler"
                                MotionMenu {
                                    id:fxMenu
                                    MenuItem {text:win.fxName(fxRow.fx.type);enabled:false}
                                    Repeater {
                                        model:["blur","mono","green","quiet","boost","left","right"].includes(fxRow.fx.type)?[25,50,75,100]:[]
                                        MenuItem {
                                            required property int modelData
                                            text:"Intensité · "+modelData+" %"
                                            onTriggered:{const f=fxRow.fx;ed.editEffect(fxRow.index,f.type,f.at,f.length,f.lane,modelData)}
                                        }
                                    }
                                    MenuItem {text:"Copier l’effet";onTriggered:ed.archiveEffect(fxRow.index)}
                                    MenuItem {text:"Dupliquer";onTriggered:ed.cloneEffect(fxRow.index)}
                                    MenuItem {text:"Supprimer l’effet…";onTriggered:{
                                        win.removeFx(fxRow.index)
                                    }}
                                }
                            }
                            Repeater {model:2;Rectangle {x:index?block.width-5:3;y:8;width:2;height:13;color:win.mint;opacity:0.65}}
                        }
                    }
                }
                ClipRows { id:visualRows; objectName:"visualRows"; visual: true }
                Rectangle {id: track; objectName:"track"; Layout.fillWidth:true; Layout.fillHeight:true; color:ed.baseFrames || !ed.count ? "#292929" : "transparent"; radius:4; clip:true
                    Layout.minimumHeight: ed.baseFrames ? 30 : 0
                    Layout.preferredHeight: Layout.minimumHeight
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

                    TimelineArea {
                        anchors.fill: parent
                        hint: ed.baseFrames ? "Cliquez pour déplacer la tête de lecture.\nDouble-cliquez pour couper à cet endroit." : win.trackHelp
                        acceptedButtons: ed.count && !ed.audioOnly ? Qt.LeftButton : Qt.NoButton
                        enabled: !ed.busy
                        function frameAt(x) { return Math.max(0, Math.min(ed.count - 1, win.viewStart+Math.floor(x * win.span / width))) }
                        onPressed: mouse => ed.selectAt(frameAt(mouse.x))
                        onPositionChanged: mouse => { if (pressed) ed.selectAt(frameAt(mouse.x)) }
                        onDoubleClicked: mouse => { if (ed.baseFrames) ed.splitAt(frameAt(mouse.x)) }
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
                    TimelineArea {
                        anchors.fill: parent; enabled: !ed.busy
                        hint: "Son lié : cliquez pour vous positionner.\nDouble-cliquez pour couper le son et l’image ensemble."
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
        Txt {id:statusLine; text:ed.status||"Prêt"; Layout.fillWidth:true; color:win.soft; font.pixelSize:12; wrapMode:Text.WrapAnywhere}
    }
}
