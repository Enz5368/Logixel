import QtQuick

Item {
    id: liquid
    property url artwork
    property real fraction: -1
    property color tint: "#a8c9c5"
    property bool animate: true
    property real phase: 0
    property real amplitude: 1
    clip: true
    Rectangle {
        anchors.bottom: parent.bottom
        width: parent.width
        height: parent.height*Math.max(0,liquid.fraction)
        color: liquid.tint
        visible: !liquid.animate && liquid.fraction>=0
    }
    Timer {
        interval: 40
        running: liquid.visible && liquid.animate && liquid.width>0 && liquid.height>0
        repeat: true
        onTriggered: { liquid.phase=(liquid.phase+0.16)%(Math.PI*2); surface.requestPaint() }
    }
    Canvas {
        id: surface
        anchors.fill: parent
        visible: liquid.animate
        property string imagePath:liquid.artwork.toString()
        property string loaded:""
        onImagePathChanged:{
            if (loaded) unloadImage(loaded)
            loaded=imagePath
            if (loaded) loadImage(loaded)
        }
        onImageLoaded:requestPaint()
        onPaint: {
            const ctx=getContext("2d")
            ctx.clearRect(0,0,width,height)
            const unknown=liquid.fraction<0
            const y=height*(unknown?0.76:1-liquid.fraction)
            const wave=Math.min(5,height*0.08)*liquid.amplitude
            ctx.fillStyle=liquid.tint
            ctx.beginPath()
            ctx.moveTo(0,height)
            for (let i=0;i<=40;i++) {
                const x=i/40
                ctx.lineTo(width*x,y+wave*(Math.sin(7*x+liquid.phase)+0.4*Math.cos(13*x-liquid.phase)))
            }
            ctx.lineTo(width,height)
            ctx.closePath()
            ctx.fill()
            if (loaded && isImageLoaded(loaded)) {
                ctx.save()
                ctx.clip()
                ctx.drawImage(loaded,0,0,width,height)
                ctx.restore()
            }
        }
    }
}
