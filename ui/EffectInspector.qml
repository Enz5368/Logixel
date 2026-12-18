import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs

ColumnLayout {
    id: inspector
    required property var host
    required property var editor
    readonly property int idx:host.selectedFx
    readonly property var fx:editor.effects[idx] || ({})
    readonly property bool audio:host.audioFx(fx.type)
    readonly property bool blend:!audio && !["mirror","vertical","green","cutout"].includes(fx.type)
    readonly property bool animate:blend || ["quiet","boost"].includes(fx.type)
    readonly property int local:editor.cursor-(fx.at||0)+(fx.phase||0)
    readonly property var saved:JSON.parse(host.prefs.presetsJson)
    enabled:!editor.busy && idx>=0
    spacing:5
    readonly property real centerX:horizontal.readValue()
    readonly property real centerY:vertical.readValue()
    readonly property real diameter:Math.max(2,sizeControl.readValue())
    function placeMask(x,y) {
        const data={}
        for (const [name,n] of [["mx",x],["my",y]]) {
            const keys=fx[name+"Keys"] || []
            if (!keys.length) data[name]=Math.round(n)
            else data[name+"Keys"]=keys.filter(p=>p.at!==local).concat([{at:local,value:Math.round(n)}]).sort((a,b)=>a.at-b.at)
        }
        patch(data)
    }
    function sizeMask(n) {sizeControl.commit(Math.round(n))}
    function patch(data) {if (idx>=0) editor.configureEffect(idx,data)}
    function edit(name,v) {const obj={};obj[name]=v;patch(obj)}
    function key(name,value) {
        const k=name+"Keys"
        const keys=(fx[k] || []).filter(p=>p.at!==local)
        if (value!==undefined) keys.push({at:local,value:value})
        edit(k,keys.sort((a,b)=>a.at-b.at))
    }
    Label {text:host.fxName(fx.type || "");font.bold:true;Layout.fillWidth:true;elide:Text.ElideRight}
    TextField {Layout.fillWidth:true;placeholderText:"Nom du bloc";text:fx.title||"";onEditingFinished:if (visible && text!==(fx.title||"")) inspector.edit("title",text)}
    RowLayout {
        Layout.fillWidth:true
        Button {Layout.fillWidth:true;implicitWidth:87;text:fx.disabled?"Activer":"Désactiver";onClicked:inspector.edit("disabled",!fx.disabled)}
        Button {Layout.fillWidth:true;implicitWidth:76;text:fx.locked?"Libérer":"Fixer";onClicked:inspector.edit("locked",!fx.locked)}
    }
    Label {text:fx.owner?"Attaché au clip":audio?"Mix complet":fx.below?"Pistes inférieures":"Piste "+(fx.lane??0)}
    ComboBox {
        Layout.fillWidth:true
        readonly property var choices:audio?editor.audioTracks.concat(editor.visualTracks.filter(c=>c.audio)):editor.visualTracks
        model:[audio?"Mix complet":"Cette piste"].concat(choices.map(c=>c.name+" · "+host.tc(c.offset)))
        currentIndex:choices.findIndex(c=>c.id===fx.owner)+1
        onActivated:i=>inspector.patch({owner:i?choices[i-1].id:"",anchor:i?choices[i-1].offset-choices[i-1].in:0,below:false})
    }
    CheckBox {visible:!audio && !fx.owner;text:"Pistes inférieures";checked:!!fx.below;onClicked:inspector.edit("below",checked)}
    RowLayout {
        Button {implicitWidth:34;text:"↑";enabled:idx>0;onClicked:editor.orderEffect(idx,-1)}
        Button {implicitWidth:34;text:"↓";enabled:idx<editor.effects.length-1;onClicked:editor.orderEffect(idx,1)}
        Button {implicitWidth:90;text:"Dupliquer";onClicked:editor.cloneEffect(idx)}
    }
    component Adjust: ColumnLayout {
        id:field
        required property string label
        required property string prop
        property int initial:50
        property bool keys:true
        property int high:100
        readonly property var points:inspector.fx[prop+"Keys"] || []
        readonly property var here:points.find(k=>k.at===inspector.local)
        function readValue() {
            if (!keys || !points.length) return inspector.fx[prop]??initial
            let i=points.findIndex(p=>p.at>inspector.local)
            if (i===-1) return points[points.length-1].value
            if (i===0) return points[0].value
            const a=points[i-1], b=points[i]
            let t=(inspector.local-a.at)/Math.max(1,b.at-a.at)
            if (fx.curve==="ease") t=t*t*(3-2*t)
            if (fx.curve==="hold") t=0
            if (fx.curve==="in") t=t*t
            if (fx.curve==="out") t=1-(1-t)*(1-t)
            return Math.round(a.value+t*(b.value-a.value))
        }
        function commit(n) {
            if (keys && points.length) inspector.key(prop,n)
            else inspector.edit(prop,n)
        }
        Layout.fillWidth:true
        Label {text:field.label;font.pixelSize:12}
        RowLayout {
            Slider {
                id:adjust;implicitWidth:50;Layout.fillWidth:true;from:0;to:field.high;stepSize:1
                value:field.readValue()
                onMoved:if (pressed && !field.points.length) editor.previewSetting(inspector.idx,field.prop,Math.round(value))
                onPressedChanged:if (!pressed && field.visible) field.commit(Math.round(value))
            }
            SpinBox {from:0;to:field.high;value:Math.round(adjust.value);editable:true;implicitWidth:120;onValueModified:field.commit(value)}
            Button {
                visible:field.keys;implicitWidth:26;text:field.here?"◆":"◇"
                enabled:inspector.local>=(fx.phase||0) && inspector.local<(fx.phase||0)+fx.length
                onClicked:inspector.key(field.prop,field.here?undefined:Math.round(adjust.value))
            }
        }
        Flow {
            visible:field.keys && field.points.length>0
            Layout.fillWidth:true;spacing:2
            Repeater {model:field.points
                Button {required property var modelData;text:(modelData.at/30).toFixed(2)+" s";implicitHeight:22
                    implicitWidth:60
                    onClicked:editor.seek(fx.at+modelData.at-(fx.phase||0))
                    onPressAndHold: {
                        const list=field.points.filter(p=>p.at!==modelData.at && p.at!==inspector.local)
                        list.push({at:inspector.local,value:modelData.value})
                        inspector.edit(field.prop+"Keys",list.sort((a,b)=>a.at-b.at))
                    }
                    ToolTip.visible:hovered
                    ToolTip.text:"Clic pour atteindre · Maintenir pour déplacer au curseur"
                }
            }
        }
    }
    Adjust {visible:animate || ["green","left","right"].includes(fx.type);label:"Intensité (%)";prop:"amount";keys:animate}
    Adjust {visible:animate;label:"Fondu entrée / sortie (images)";prop:"fade";initial:0;high:Math.floor((fx.length||1)/2);keys:false}
    ComboBox {visible:animate;Layout.fillWidth:true;model:["Linéaire","Constante","Accélération","Décélération","Progressive"]
        readonly property var curves:["linear","hold","in","out","ease"]
        currentIndex:Math.max(0,curves.indexOf(fx.curve));onActivated:i=>inspector.edit("curve",curves[i])}
    ColumnLayout {
        visible:fx.type==="cutout"
        Adjust {label:"Sensibilité (%)";prop:"threshold";keys:false}
        Adjust {label:"Contour · éroder / dilater";prop:"edge";keys:false}
        Adjust {label:"Adoucir le contour";prop:"smooth";initial:10;keys:false}
        Adjust {label:"Stabilité temporelle";prop:"stability";initial:20;keys:false}
    }
    Button {visible:fx.type==="green";text:"Couleur à retirer…";onClicked:picker.open()}
    Button {visible:fx.type==="green";text:host.pickingColor?"Annuler la pipette":"Pipette dans l’aperçu"
        onClicked:{host.showTimeline();host.pickingColor=!host.pickingColor}}
    ColorDialog {id:picker;onAccepted:inspector.edit("color",selectedColor.toString())}
    ComboBox {visible:blend;Layout.fillWidth:true;model:["Sans masque","Ellipse","Rectangle"]
        currentIndex:fx.mask==="ellipse"?1:fx.mask==="rect"?2:0
        onActivated:i=>inspector.edit("mask",["","ellipse","rect"][i])}
    ColumnLayout {
        visible:blend && !!fx.mask
        Adjust {id:horizontal;label:"Centre X (%)";prop:"mx"}
        Adjust {id:vertical;label:"Centre Y (%)";prop:"my"}
        Adjust {id:sizeControl;label:"Taille (%)";prop:"radius"}
        Adjust {label:"Bord progressif (%)";prop:"soft";initial:0;keys:false}
        Button {visible:!!fx.owner;text:editor.tracking?"Arrêter le suivi":"Suivre cette zone"
            onClicked:editor.tracking?editor.stopTracking():editor.trackMask(idx,false)}
        Button {visible:!!fx.owner && !editor.tracking;text:"Suivre le plus grand visage";onClicked:editor.trackMask(idx,true)}
        Label {visible:fx.lost>=0;Layout.fillWidth:true;wrapMode:Text.WordWrap;color:"#e9bd89";text:"Suivi perdu à "+host.tc((fx.at||0)+(fx.lost||0))+" · Vérifier la suite"}
        CheckBox {text:"Inverser le masque";checked:!!fx.inverse;onClicked:inspector.edit("inverse",checked)}
    }
    TextField {id:presetName;placeholderText:"Nom du préréglage";Layout.fillWidth:true}
    Button {text:"Mémoriser";enabled:!!presetName.text.trim()
        onClicked:{
            const db=Object.assign({},inspector.saved)
            const data=Object.assign({},fx)
            for (const k of ["id","lane","owner","anchor","at","length","locked","disabled","phase"]) delete data[k]
            db[presetName.text.trim()]=data
            host.prefs.presetsJson=JSON.stringify(db)
        }}
    Repeater {model:Object.keys(saved).filter(k=>saved[k].type===fx.type)
        RowLayout {
            required property string modelData
            Button {Layout.fillWidth:true;text:modelData;onClicked:inspector.patch(saved[modelData])}
            Button {text:"×";implicitWidth:28;onClicked:{const db=Object.assign({},saved);delete db[modelData];host.prefs.presetsJson=JSON.stringify(db)}}
        }
    }
    Button {text:"Réinitialiser";onClicked:inspector.patch({amount:100,threshold:50,edge:50,smooth:10,stability:20,mask:"",fade:0,amountKeys:[],mxKeys:[],myKeys:[],radiusKeys:[],color:"#00ff00",curve:"linear",inverse:false,soft:0,mx:50,my:50,radius:50})}
    Rectangle {Layout.fillWidth:true;height:1;color:"#545454"}
}
