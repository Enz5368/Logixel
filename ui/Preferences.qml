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
