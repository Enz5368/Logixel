"""Follow a textured region using local correlation. Stop when confidence drops."""
import json
import subprocess


def track(source, ffmpeg, start, count, mx, my, diameter, face):
    import cv2
    import numpy as np
    cv2.setNumThreads(2)
    count=int(count)
    cmd=[ffmpeg,"-v","error","-nostdin","-ss",start,"-i",source,"-frames:v",str(count),
         "-vf","fps=30,scale=384:384,format=gray","-f","rawvideo","-"]
    x,y=[round(float(t)*3.84) for t in (mx,my)]
    radius=max(8,min(80,round(float(diameter)*1.92)))
    path=[]
    with subprocess.Popen(cmd,stdout=subprocess.PIPE) as decoder:
        for index in range(count):
            data=decoder.stdout.read(384*384)
            if len(data)!=384*384:
                break
            image=np.frombuffer(data,dtype=np.uint8).reshape((384,384))
            if index==0:
                if face=="1":
                    detector=cv2.CascadeClassifier(cv2.data.haarcascades+"haarcascade_frontalface_default.xml")
                    faces=detector.detectMultiScale(image,1.1,5,minSize=(24,24))
                    if not len(faces):
                        break
                    a,b,w,h=map(int,max(faces,key=lambda v:v[2]*v[3]))
                    x,y=a+w//2,b+h//2
                    diameter=min(100,max(w,h)*1.55/3.84)
                    radius=min(80,max(w,h)//2)
                radius=min(radius,x,384-x,y,384-y)
                if radius<4:
                    break
                template=image[y-radius:y+radius,x-radius:x+radius].copy()
                if template.std()<4:
                    break
            else:
                x0,y0=max(0,x-radius-27),max(0,y-radius-27)
                window=image[y0:y+radius+27,x0:x+radius+27]
                scores=cv2.matchTemplate(window,template,cv2.TM_CCOEFF_NORMED)
                _,confidence,_,point=cv2.minMaxLoc(scores)
                if confidence<.56:
                    break
                x,y=x0+point[0]+radius,y0+point[1]+radius
            path.append((index,round(x/3.84,2),round(y/3.84,2)))
        if len(path)<count:
            decoder.terminate()
    # Keep corrections editable and limit filter-graph complexity.
    step=max(1,(len(path)+21)//22)
    keys=path[::step]
    if keys and keys[-1]!=path[-1]:
        keys.append(path[-1])
    print(json.dumps(dict(keys=keys,radius=float(diameter),lost=len(path) if len(path)<count else -1)))
