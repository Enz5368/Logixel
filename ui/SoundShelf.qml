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
    readonly property var groups: JSON.parse(prefs.soundGroups || "{}")
    function assignGroup(uid, name) {
        const updated=Object.assign({},groups)
        if (name.trim()) updated[uid]=name.trim()
        else delete updated[uid]
        prefs.soundGroups=JSON.stringify(updated)
    }
    Dialog {
        id:sample
        property var entry:null
        title:"Préparer un son"
        parent:Overlay.overlay;anchors.centerIn:parent;modal:true
        width:Math.min(390,parent.width-30)
        function edit(item) {
            root.stop()
            entry=item
            beginMs.value=0;endMs.value=durationMs
            rate.value=100;pitch.value=0;groupName.text=root.groups[item.uid] || ""
            open()
        }
        readonly property int durationMs:entry?Math.max(1,Math.round(entry.seconds*1000)):1
        ColumnLayout {
            anchors.fill:parent
            Label {text:sample.entry?.name || "";Layout.fillWidth:true;elide:Text.ElideRight;font.bold:true}
            GridLayout {
                columns:2
                Label {text:"Début (ms)"}
                SpinBox {id:beginMs;editable:true;to:sample.durationMs-1;stepSize:10}
                Label {text:"Fin (ms)"}
                SpinBox {id:endMs;editable:true;from:1;to:sample.durationMs;stepSize:10}
                Label {text:"Vitesse (%)"}
                SpinBox {id:rate;editable:true;from:50;to:200}
                Label {text:"Tonalité (demi-tons)"}
                SpinBox {id:pitch;editable:true;from:-12;to:12}
            }
            Label {visible:beginMs.value>=endMs.value;text:"La fin doit suivre le début.";color:"#ffab91"}
            TextField {id:groupName;placeholderText:"Catégorie personnelle";Layout.fillWidth:true;maximumLength:40}
            Button {text:"Enregistrer la catégorie";onClicked:{root.assignGroup(sample.entry.uid,groupName.text);sample.close()}}
        }
        footer:DialogButtonBox {
            Button {text:"Annuler";onClicked:sample.close()}
            Button {
                text:"Insérer au curseur"
                enabled:beginMs.value<endMs.value && !root.editor.busy
                onClicked:{
                    const item=sample.entry
                    if (!root.editor.prepareSound(item.path,root.editor.cursor,beginMs.value/1000,endMs.value/1000,rate.value,pitch.value)) {
                        root.host.notify("Impossible de préparer cet extrait.");return
                    }
                    root.host.showTimeline()
                    root.remember(item)
                    sample.close()
                }
            }
        }
    }
    function remember(m) {
        prefs.soundHistory=JSON.stringify([m.uid].concat(recent.filter(k=>k!==m.uid)).slice(0,100))
    }
    property bool hoverPlaying:false
    readonly property var stars:JSON.parse(prefs.soundStars)
    readonly property var recent:JSON.parse(prefs.soundHistory)
    readonly property var filtered:{
        const terms=fold(query.text.trim()).split(/\s+/)
        const list=catalog.items.filter(m=>(category.currentIndex<1 ||
            (category.currentIndex===1?stars.includes(m.uid):category.currentIndex===2?recent.includes(m.uid):category.currentIndex>=9?("Perso · "+groups[m.uid])===category.currentText:m.category===category.currentText))
            && terms.every(term=>fold([m.name,m.original,m.tags,m.category,groups[m.uid]].join(" ")).includes(term)))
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
        if (editor.playing) editor.toggle()
        if (current?.uid===m.uid && !hover) {hoverPlaying=false;player.toggle();return}
        stop()
        if (player.audition(m.path)) {current=m;hoverPlaying=hover}
        else host.notify(player.status,false)
    }
    function place(m,at) {
        stop()
        host.showTimeline()
        if (!editor.dropSound(m.path,at)) {host.notify("Ajout impossible · "+editor.status,false);return}
        remember(m)
        host.notify(m.name+" ajouté",true)
    }
    Connections {
        target:root.editor
        function onChanged() {if (root.editor.playing && player.playing) root.stop()}
    }
    onVisibleChanged:if (!visible) stop()
    Component.onCompleted:catalog.scan(prefs.soundFolder)
    SoundCatalog {id:catalog;objectName:"soundCatalog"}
    Preview {id:player;objectName:"soundMonitor";visible:false;monitorGain:root.prefs.soundVolume;repeatMonitor:loop.checked}
    FolderDialog {id:folder;title:"Dossier de sons personnels"
        onAccepted:{root.prefs.soundFolder=selectedFolder.toString();catalog.scan(selectedFolder)}}
    RowLayout {
        Button {implicitWidth:66;implicitHeight:26;hoverEnabled:true;ToolTip.visible:hovered;ToolTip.delay:500;ToolTip.text:"Retour aux effets";text:"‹ Effets";onClicked:root.back()}
        Label {text:catalog.running?"Analyse…":root.filtered.length+(root.filtered.length===1?" son":" sons");Layout.fillWidth:true;elide:Text.ElideRight}
        Button {hoverEnabled:true;ToolTip.visible:hovered;ToolTip.delay:500;ToolTip.text:"Dossiers, affichage et écoute au survol";text:"⋯";implicitHeight:26;implicitWidth:32;onClicked:options.popup()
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
    TextField {hoverEnabled:true;ToolTip.visible:hovered;ToolTip.delay:500;ToolTip.text:"Filtrer par mots du nom, catégorie ou étiquette";id:query;implicitHeight:29;objectName:"soundSearch";placeholderText:"Rechercher un son";Layout.fillWidth:true}
    ComboBox {hoverEnabled:true;ToolTip.visible:hovered;ToolTip.delay:500;ToolTip.text:"Filtrer les sons par catégorie";id:category;implicitHeight:29;Layout.fillWidth:true;model:["Tous les sons","Favoris","Récents","Réactions et rires","Jeux et Internet","Musiques","Bruitages et transitions","Répliques et humour","Non classés"].concat([...new Set(Object.values(root.groups))].sort().map(g=>"Perso · "+g))}
    ComboBox {hoverEnabled:true;ToolTip.visible:hovered;ToolTip.delay:500;ToolTip.text:"Modifier le tri";id:order;implicitHeight:29;Layout.fillWidth:true;model:["Tri par nom","Par durée","Par utilisation"];visible:root.height>360}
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
            Rectangle {
                visible:card.active
                x:6;y:25;height:17;radius:2;color:"#506bcbbb"
                width:card.active?(card.width-12)*(player.cursor+1)/Math.max(1,player.count):0
            }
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
                onPressed:m=>{delay.stop();origin=Qt.point(m.x,m.y)}
                property point origin
                onReleased:m=>{
                    root.host.fxDrop=-1
                    if (Math.hypot(m.x-origin.x,m.y-origin.y)>4) {
                        const at=dest(m);if(at>=0)root.place(card.entry,at)
                    } else if (m.y>=23) {
                        if (!card.active)root.listen(card.entry,false)
                        if (!card.active)return
                        root.hoverPlaying=false
                        player.seek(Math.round(Math.max(0,Math.min(1,(m.x-6)/(width-12)))*(player.count-1)))
                        if (!player.playing)player.toggle()
                    } else sample.edit(card.entry)
                }
                ToolTip.visible:containsMouse && !pressed
                ToolTip.delay:500
                ToolTip.text:(mouseY>=23?"Cliquer pour écouter ici":"Cliquer pour découper, régler ou classer")+" · "+card.entry.original+" · "+card.entry.category+" · "+card.entry.sample_rate+" Hz"
            }
            RowLayout {
                x:3;y:46;width:parent.width-6;spacing:1
                Button {hoverEnabled:true;ToolTip.visible:hovered;ToolTip.delay:500;ToolTip.text:"Écouter ou mettre en pause";text:card.active && player.playing?"Ⅱ":"▶";enabled:!card.entry.invalid;implicitWidth:25;implicitHeight:26;onClicked:root.listen(card.entry,false)}
                Label {text:card.entry.invalid?"Illisible":Number(card.entry.seconds).toFixed(1)+" s";visible:card.width>130;Layout.fillWidth:true;font.pixelSize:11}
                Button {hoverEnabled:true;ToolTip.visible:hovered;ToolTip.delay:500;ToolTip.text:"Ajouter ou retirer des favoris";text:root.stars.includes(card.entry.uid)?"★":"☆";implicitHeight:26;implicitWidth:25
                    onClicked:root.prefs.soundStars=JSON.stringify(root.stars.includes(card.entry.uid)?root.stars.filter(v=>v!==card.entry.uid):root.stars.concat([card.entry.uid]))}
                Button {hoverEnabled:true;ToolTip.visible:hovered;ToolTip.delay:500;ToolTip.text:"Ajouter à la tête de lecture";text:"+";implicitWidth:25;implicitHeight:26;enabled:!root.editor.busy && !card.entry.invalid;onClicked:root.place(card.entry,root.editor.cursor)}
            }
        }
    }
    Slider {enabled:!!root.current;opacity:enabled?1:0;implicitHeight:18;Layout.fillWidth:true;from:0;to:Math.max(1,player.count-1);value:player.cursor
        onMoved:{const resume=player.playing;player.seek(Math.round(value));if(resume)player.toggle()}}
    RowLayout {
        Button {
            text: "Arrêt";implicitWidth:45
            onClicked: root.stop()
            hoverEnabled: true
            ToolTip.visible: hovered
            ToolTip.delay: 500
            ToolTip.text: "Arrête la préécoute du son."
        }
        CheckBox {
            id: loop
            text: "Boucle";Layout.fillWidth:true
            hoverEnabled: true
            ToolTip.visible: hovered
            ToolTip.delay: 500
            ToolTip.text: "Répète le son pendant la préécoute uniquement. Le montage reste inchangé."
        }
    }
    RowLayout {
        Layout.fillWidth:true
        spacing:4
        Label {text:"Volume";visible:root.width>=212}
        SpinBox {
            id: previewVolume;objectName:"monitorVolume"
            Layout.fillWidth: true
            Layout.minimumWidth: 86
            implicitHeight: 34
            leftPadding: 4; rightPadding: 29
            up.indicator: Rectangle {
                x:previewVolume.width-width;implicitWidth:26;implicitHeight:17
                color:previewVolume.up.pressed?"#55555b":"#333338"
                Label {anchors.centerIn:parent;text:"▲";font.pixelSize:10}
            }
            down.indicator: Rectangle {
                x:previewVolume.width-width;y:17;implicitWidth:26;implicitHeight:17
                color:previewVolume.down.pressed?"#55555b":"#333338"
                Label {anchors.centerIn:parent;text:"▼";font.pixelSize:10}
            }
            from: 0
            to: 100
            editable: true
            value: root.prefs.soundVolume
            onValueModified: root.prefs.soundVolume = value
            Accessible.name: "Volume de la préécoute en pourcentage"
            hoverEnabled: true
            ToolTip.visible: hovered
            ToolTip.delay: 500
            ToolTip.text: "Volume de la préécoute : saisissez un nombre de 0 à 100 ou utilisez les flèches."
        }
        Label {text:"%"}
        Button {
            icon.source:"reset.svg";icon.width:16;icon.height:16;icon.color:"#f2f0eb"
            Accessible.name:"Réinitialiser le volume"
            implicitWidth:30;implicitHeight:34;padding:4
            onClicked:root.prefs.soundVolume=60
            hoverEnabled:true; ToolTip.visible:hovered; ToolTip.delay:500
            ToolTip.text:"Réinitialiser le volume de préécoute à 60 %"
        }
    }
}
