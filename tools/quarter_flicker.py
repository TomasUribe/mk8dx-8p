#!/usr/bin/env python3
"""Flicker measure for the top-left quarter of a capture: tools/quarter_flicker.py <video> (writes vid15.npy)"""
import cv2, numpy as np, sys
cap=cv2.VideoCapture(sys.argv[1])
fps=cap.get(cv2.CAP_PROP_FPS); n=int(cap.get(cv2.CAP_PROP_FRAME_COUNT))
W=int(cap.get(cv2.CAP_PROP_FRAME_WIDTH)); H=int(cap.get(cv2.CAP_PROP_FRAME_HEIGHT))
print('fps',fps,'frames',n,'size',W,H, flush=True)
prev=[None,None]; out=[]
i=0
while True:
    ok,f=cap.read()
    if not ok: break
    g=cv2.cvtColor(cv2.resize(f,(W//4,H//4),interpolation=cv2.INTER_AREA),cv2.COLOR_BGR2GRAY).astype(np.int16)
    h,w=g.shape
    L=g[h//10:h//2-h//20, w//40:w//4-w//40]   # left half of top-left quarter
    R=g[h//10:h//2-h//20, w//4+w//40:w//2-w//40]
    Q=g[h//10:h//2-h//20, w//2+w//40:3*w//4]  # top-right quarter (P2) reference
    cur=(L,R,Q)
    row=[i]
    for k in range(3):
        a=np.abs(cur[k]-prev[0][k]).mean() if prev[0] is not None else 0
        b=np.abs(cur[k]-prev[1][k]).mean() if prev[1] is not None else 0
        row+= [a,b]
    out.append(row)
    prev=[cur,prev[0]]
    i+=1
np.save('vid15.npy',np.array(out))
print('done',i)
