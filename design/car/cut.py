"""Вырезает машину из фото: python cut.py фото. Нужны onnxruntime, opencv, pillow и модель mdl/isnet-general-use.onnx (выпуск rembg v0.0.0)."""
import sys,numpy as np,cv2,onnxruntime as ort
from PIL import Image
im=Image.open(sys.argv[1]).convert('RGB'); X0,Y0,X1,Y1=140,1020,1460,1660
crop=im.crop((X0,Y0,X1,Y1)); a=np.array(crop)
s=ort.InferenceSession('mdl/isnet-general-use.onnx',providers=['CPUExecutionProvider'])
t=cv2.resize(a,(1024,1024),interpolation=cv2.INTER_AREA).astype('f4')/255-.5
o=s.run(None,{s.get_inputs()[0].name:t.transpose(2,0,1)[None]})[0][0,0]
o=(o-o.min())/(o.max()-o.min()); m=cv2.resize(o,crop.size)
np.save('m.npy',m); cv2.imwrite('m.png',(m*255).astype('u1')); crop.save('crop.png')
v=a*m[...,None]+np.array([200,40,200])*(1-m[...,None]); Image.fromarray(v.astype('u1')).save('cut.png')
