import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs
import Logixel 1.0

ColumnLayout {
    id: root
    required property var host
    required property var editor
    required property Item panel
    required property Item scaleItem
    readonly property var prefs:host.prefs
    signal back()
    property var current:null
    property bool hoverPlaying:false
    readonly property var stars:JSON.parse(prefs.soundStars)
    readonly property var recent:JSON.parse(prefs.soundHistory)
    readonly property var filtered:{
        const term=fold(query.text)
        const list=catalog.items.filter(m=>(category.currentIndex<1 ||
            (category.currentIndex===1?stars.includes(m.uid):category.currentIndex===2?recent.includes(m.uid):m.category===category.currentText))
            && fold([m.name,m.original,m.tags,m.category].join(" ")).includes(term))
        if (category.currentIndex===2 || order.currentIndex===2) list.sort((a,b)=>(recent.includes(a.uid)?recent.indexOf(a.uid):9999)-(recent.includes(b.uid)?recent.indexOf(b.uid):9999))
        else if (order.currentIndex===1) list.sort((a,b)=>a.seconds-b.seconds)
        else list.sort((a,b)=>a.name.localeCompare(b.name))
        return list
    }
    function fold(s) {return s.normalize("NFD").replace(/[\u0300-\u036f]/g,"").toLowerCase()}
    function stop() {
        hoverPlaying=false
        if (player.playing) player.toggle()
        current=null
    }
    function listen(m,hover) {
        if (m.invalid) return
        if (current===m && !hover) {hoverPlaying=false;player.toggle();return}
        stop()
        if (player.audition(m.path)) {current=m;hoverPlaying=hover}
        else host.notify(player.status,false)
    }
    function place(m,at) {
        stop()
        host.showTimeline()
        if (!editor.dropSound(m.path,at)) {host.notify("Ajout impossible · "+editor.status,false);return}
        prefs.soundHistory=JSON.stringify([m.uid].concat(recent.filter(k=>k!==m.uid)).slice(0,100))
        host.notify(m.name+" ajouté",true)
    }
    onVisibleChanged:if (!visible) stop()
    Component.onCompleted:catalog.scan(prefs.soundFolder)
    SoundCatalog {id:catalog;objectName:"soundCatalog"}
    Preview {id:player;objectName:"soundMonitor";visible:false;monitorGain:root.prefs.soundVolume;repeatMonitor:loop.checked}
    FolderDialog {id:folder;title:"Dossier de sons personnels"
        onAccepted:{root.prefs.soundFolder=selectedFolder.toString();catalog.scan(selectedFolder)}}
    RowLayout {
        Button {implicitWidth:66;implicitHeight:26;text:"‹ Effets";onClicked:root.back()}
        Label {text:catalog.running?"Analyse…":root.filtered.length+(root.filtered.length===1?" son":" sons");Layout.fillWidth:true;elide:Text.ElideRight}
        Button {text:"⋯";implicitHeight:26;implicitWidth:32;onClicked:options.popup()
            Menu {
                id:options
                MenuItem {text:"Actualiser";enabled:!catalog.running;onTriggered:catalog.scan(root.prefs.soundFolder)}
                MenuItem {text:"Dossier personnel…";enabled:!catalog.running;onTriggered:folder.open()}
                MenuItem {text:"Oublier le dossier";enabled:!!root.prefs.soundFolder && !catalog.running;onTriggered:{root.prefs.soundFolder="";catalog.scan("")}}
                MenuItem {text:"Écoute au survol";checkable:true;checked:root.prefs.soundHover;onTriggered:root.prefs.soundHover=checked}
                MenuItem {text:"Grille";checkable:true;checked:root.prefs.soundsGrid;onTriggered:root.prefs.soundsGrid=checked}
            }
        }
    }
    TextField {id:query;implicitHeight:29;objectName:"soundSearch";placeholderText:"Rechercher un son";Layout.fillWidth:true}
    ComboBox {id:category;implicitHeight:29;Layout.fillWidth:true;model:["Tous les sons","Favoris","Récents","Réactions et rires","Jeux et Internet","Musiques","Bruitages et transitions","Répliques et humour","Non classés"]}
    ComboBox {id:order;implicitHeight:29;Layout.fillWidth:true;model:["Tri par nom","Par durée","Par utilisation"];visible:root.height>360}
    Label {visible:!catalog.running && !root.filtered.length;text:catalog.failure || "Aucun son trouvé";wrapMode:Text.Wrap;Layout.fillWidth:true}
    GridView {
        id:view;objectName:"soundGrid";clip:true;Layout.fillHeight:true;Layout.fillWidth:true
        cellWidth:Math.floor(width/(root.prefs.soundsGrid?2:1));cellHeight:82
        model:root.filtered
        ScrollBar.vertical:ScrollBar {}
        delegate:Rectangle {
            id:card
            required property var modelData
            readonly property var entry:modelData
            readonly property bool active:root.current?.uid===entry.uid
            width:view.cellWidth-5;height:77;radius:5;color:active?"#3b3732":area.containsMouse?"#313135":"#262629"
            Label {x:6;y:5;width:parent.width-12;elide:Text.ElideRight;text:card.entry.name;font.pixelSize:12}
            Canvas {
                x:6;y:25;width:parent.width-12;height:17
                onPaint:{
                    const c=getContext("2d");c.clearRect(0,0,width,height)
                    c.fillStyle="#87b4ac"
                    const wave=card.entry.wave || []
                    for (let i=0;i<wave.length;i++) c.fillRect(i*width/96,(1-wave[i])*height/2,Math.max(1,width/110),Math.max(1,wave[i]*height))
                }
            }
            MouseArea {
                id:area;width:parent.width;height:44;preventStealing:true;hoverEnabled:true
                enabled:!card.entry.invalid && !root.editor.busy
                cursorShape:pressed?Qt.ClosedHandCursor:Qt.OpenHandCursor
                Timer {id:delay;interval:420;onTriggered:if (area.containsMouse && !area.pressed && !player.playing) root.listen(card.entry,true)}
                onEntered:if (root.prefs.soundHover) delay.restart()
                onExited:{delay.stop();if (root.hoverPlaying && card.active) root.stop()}
                function dest(m) {
                    const p=mapToItem(root.panel,m.x,m.y),r=mapToItem(root.scaleItem,m.x,m.y)
                    return p.y>=0 && p.y<root.panel.height && r.x>=0 && r.x<root.scaleItem.width?
                        root.host.snapped(root.host.viewStart+r.x*root.host.span/root.scaleItem.width,m.modifiers,Math.round(card.entry.seconds*30)):-1
                }
                onPositionChanged:m=>{if(pressed) root.host.fxDrop=dest(m)}
                onCanceled:root.host.fxDrop=-1
                onReleased:m=>{root.host.fxDrop=-1;const at=dest(m);if(at>=0) root.place(card.entry,at)}
                ToolTip.visible:containsMouse && !pressed
                ToolTip.delay:700
                ToolTip.text:card.entry.original+" · "+card.entry.category+" · "+card.entry.sample_rate+" Hz"
            }
            RowLayout {
                x:3;y:46;width:parent.width-6;spacing:1
                Button {text:card.active && player.playing?"Ⅱ":"▶";enabled:!card.entry.invalid;implicitWidth:25;implicitHeight:26;onClicked:root.listen(card.entry,false)}
                Label {text:card.entry.invalid?"Illisible":Number(card.entry.seconds).toFixed(1)+" s";visible:card.width>130;Layout.fillWidth:true;font.pixelSize:11}
                Button {text:root.stars.includes(card.entry.uid)?"★":"☆";implicitHeight:26;implicitWidth:25
                    onClicked:root.prefs.soundStars=JSON.stringify(root.stars.includes(card.entry.uid)?root.stars.filter(v=>v!==card.entry.uid):root.stars.concat([card.entry.uid]))}
                Button {text:"+";implicitWidth:25;implicitHeight:26;enabled:!root.editor.busy && !card.entry.invalid;onClicked:root.place(card.entry,root.editor.cursor)}
            }
        }
    }
    Slider {visible:!!root.current;Layout.fillWidth:true;from:0;to:Math.max(1,player.count-1);value:player.cursor
        onMoved:{const resume=player.playing;player.seek(Math.round(value));if(resume)player.toggle()}}
    RowLayout {
        Button {
            text: "Arrêt"
            onClicked: root.stop()
            hoverEnabled: true
            ToolTip.visible: hovered
            ToolTip.delay: 450
            ToolTip.text: "Arrête la préécoute du son."
        }
        CheckBox {
            id: loop
            text: "Boucle"
            hoverEnabled: true
            ToolTip.visible: hovered
            ToolTip.delay: 450
            ToolTip.text: "Répète le son pendant la préécoute uniquement. Le montage reste inchangé."
        }
        SpinBox {
            id: previewVolume
            Layout.fillWidth: true
            Layout.minimumWidth: 62
            from: 0
            to: 100
            editable: true
            value: root.prefs.soundVolume
            onValueModified: root.prefs.soundVolume = value
            Accessible.name: "Volume de la préécoute en pourcentage"
            hoverEnabled: true
            ToolTip.visible: hovered && !activeFocus
            ToolTip.delay: 450
            ToolTip.text: "Volume de la préécoute : saisissez un nombre de 0 à 100 ou utilisez les flèches."
        }
        Label { text: "%" }
    }
}
