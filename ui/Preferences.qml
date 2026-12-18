import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtCore

Dialog {
    id: panel
    title: "Apparence et interactions"
    modal: true
    anchors.centerIn: parent
    footer:DialogButtonBox {
        Button {text:"Fermer";DialogButtonBox.buttonRole:DialogButtonBox.RejectRole}
    }
    width: Math.min(460,parent.width-40)
    height: Math.min(620,parent.height-40)
    property alias prefs: prefs
    Settings {
        id: prefs
        objectName:"interactionSettings"
        location: preferencesPath
        property int motion: 0
        property bool liquid: true
        property bool economy: false
        property bool confirm: false
        property string soundFolder: ""
        property string soundStars: "[]"
        property string soundHistory: "[]"
        property bool soundHover: false
        property int soundVolume: 60
        property int previewPercent: 100
        property int autosaveSeconds: 5
        property int trackExtra: 0
        property string playKey: "Space"
        property string markerKey: "M"
        property string soundGroups: "{}"
        property bool soundsGrid: false
        property string presetsJson: "{}"
        property string fxStars: "[]"
        property string fxHistory: "[]"
        property bool hover: true
        property bool magnet: false
        property bool software: false
        property int intensity: 80
        property int libraryWidth:0
        property int inspectorWidth:0
        property int timelineHeight: 0 // 0 follows the number of tracks
        property int clip: 600
        property int asset: 1200
        property int lane: 1500
        property int project: 2000
        property int cancel: 800
    }
    ScrollView {
        id: options
        anchors.fill: parent
        clip: true
        contentWidth: availableWidth
        ColumnLayout {
            width: options.availableWidth-18
            Label {text:"Montage et récupération";font.bold:true}
            RowLayout {
                Label {text:"Aperçu des prochains imports"}
                ComboBox {
                    model:["100 %","50 %","25 %"]
                    currentIndex: [100,50,25].indexOf(prefs.previewPercent)
                    onActivated: prefs.previewPercent=[100,50,25][currentIndex]
                }
            }
            Label {Layout.fillWidth:true; wrapMode:Text.Wrap; text:"À 50 % et 25 %, un proxy temporaire est créé pour les grandes vidéos. Export depuis l’original."}
            RowLayout {
                Label {text:"Sauvegarde (s) · 0 = désactivée"}
                SpinBox {from:0;to:600;editable:true;value:prefs.autosaveSeconds;onValueModified:prefs.autosaveSeconds=value}
            }
            RowLayout {
                Label {text:"Hauteur supplémentaire des pistes (px)"}
                SpinBox {from:0;to:64;stepSize:4;value:prefs.trackExtra;onValueModified:prefs.trackExtra=value}
            }
            Button {text:"Réinitialiser l’espace de travail";onClicked:{
                prefs.libraryWidth=0;prefs.inspectorWidth=0;prefs.timelineHeight=0;prefs.trackExtra=0
            }}
            Label {text:"Raccourcis · lettre ou Space";font.bold:true}
            Repeater {
                model:[["playKey","Lecture / pause"],["markerKey","Marqueur"]]
                delegate: RowLayout {
                    required property var modelData
                    Label {text:modelData[1];Layout.preferredWidth:145}
                    TextField {
                        Layout.preferredWidth:100
                        text:prefs[modelData[0]]
                        onEditingFinished:{
                            const key=text.trim().toUpperCase()==="SPACE"?"Space":text.trim().toUpperCase()
                            const other=modelData[0]==="playKey"?prefs.markerKey:prefs.playKey
                            if ((key==="Space" || /^[A-HJ-NP-Z]$/.test(key)) && key!==other) prefs[modelData[0]]=key
                            text=prefs[modelData[0]]
                        }
                    }
                }
            }
            Label {text:"I et O sont réservées. Les doublons sont refusés."}
            ComboBox {
                Layout.fillWidth:true
                model: ["Animations complètes","Animations réduites","Animations désactivées"]
                currentIndex: prefs.motion
                onActivated: prefs.motion=currentIndex
            }
            Label {visible:!systemMotion; text:"Animations limitées par Windows"}
            RowLayout {
                Label {text:"Intensité"}
                Slider {from:0;to:100;value:prefs.intensity;onMoved:prefs.intensity=Math.round(value)}
            }
            Repeater {
                model: [["liquid","Effets liquides"],["hover","Aperçu au survol"],["magnet","Magnétisme"],["economy","Économie de ressources"],["software","Rendu logiciel au prochain lancement"],["confirm","Confirmation classique au lieu du maintien"]]
                delegate: CheckBox {
                    required property var modelData
                    text:modelData[1]
                    checked:prefs[modelData[0]]
                    onToggled:prefs[modelData[0]]=checked
                }
            }
            Label {text:"Durées de maintien en millisecondes";font.bold:true}
            Repeater {
                model:[["clip","Clip ou titre"],["asset","Média"],["lane","Piste"],["project","Projet"],["cancel","Arrêt de l’export"]]
                delegate:RowLayout {
                    required property var modelData
                    Layout.fillWidth:true
                    Label {text:modelData[1];Layout.fillWidth:true}
                    SpinBox {
                        from:300;to:5000;stepSize:100;editable:true
                        value:prefs[modelData[0]]
                        onValueModified:prefs[modelData[0]]=value
                    }
                }
            }
        }
    }
}
