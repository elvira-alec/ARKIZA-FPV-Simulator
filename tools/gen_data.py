#!/usr/bin/env python3
"""Writes data/*.json. Each entry has 'source' and 'estimate' (names of fields that are not sourced)."""
import json, math, os
root = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'data')
F60='https://www.ligpower.com/product/f60prov-fpv-motor.html'
def M(id,name,kv,st,mass,r,reff,i0,imax,cells,shaft,src,est): return dict(id=id,name=name,kv=kv,stator_mm=st,mass_g=mass,r_mohm=r,r_eff_mohm=reff,idle_a=i0,max_a=imax,cells=cells,shaft_mm=shaft,source=src,estimate=est)
# r_eff_mohm is the loaded resistance (winding + inductance + iron loss + leads + ESC). Two published
# thrust tables give about 3.1x the DC value for 22xx/23xx motors, so 3.1x is used where no RPM data exists.
motors=[
 M('f60prov_1950','T-Motor F60 Pro V 2207.5 1950KV',1950,[22,7.5],33.9,None,174,1.1,49.3,[4,6],5,F60,['r_eff_mohm (fitted to the published thrust/RPM table)','shaft_mm']),
 M('eco2_2207_1700','EMAX ECO II 2207 1700KV',1700,[22,7],33.4,72,223,1.2,38,[3,6],5,'https://shop.emax-usa.com/collections/power-systems/products/eco-ii-2207-brushless-motor-1700kv-1900kv-2400kv',['r_eff_mohm','shaft_mm']),
 M('eco2_2207_1900','EMAX ECO II 2207 1900KV',1900,[22,7],33.6,59,183,1.4,45,[3,6],5,'https://shop.emax-usa.com/collections/power-systems/products/eco-ii-2207-brushless-motor-1700kv-1900kv-2400kv',['r_eff_mohm','shaft_mm']),
 M('eco2_2306_1900','EMAX ECO II 2306 1900KV',1900,[23,6],30.2,62,192,1.3,46,[4,6],5,'https://www.flyingtech.co.uk/product/emax-eco-ii-series-2306-motor-1700kv-1900kv-2400kv/',['r_eff_mohm','shaft_mm','cells (6S test published, 4S lower bound assumed)']),
 M('xing2_2207_1855','iFlight XING2 2207 1855KV',1855,[22,7],31.6,50,155,1.3,35.08,[4,6],5,'https://shop.iflight.com/xing2-2207-4s-6s-fpv-motor-unibell-pro1464',['r_eff_mohm','idle_a','shaft_mm']),
 M('velox_2207_1950','T-Motor Velox V2207 V3 1950KV',1950,[22,7],37.1,None,166,1.32,45,[4,6],5,'https://store.tmotor.com/product/v2207-v3-kv1950-fpv-motor.html',['r_eff_mohm','cells','shaft_mm']),
 M('f1404_3800','T-Motor F1404 3800KV',3800,[14,4],9.34,195,360,0.5,19,[3,4],1.5,'https://www.ligpower.com/product/f1404-kv3800-fpv-motor.html',['r_eff_mohm (fitted to the published table)','shaft_mm']),
 M('bf0802_22000','BETAFPV 0802 22000KV (Air75 II Freestyle)',22000,[8,2],1.88,None,550,0.4,5.9,[1,1],1.0,'https://betafpv.com/products/0802-brushless-motors-2026',['r_eff_mohm (from RCINPOWER 0802 22000KV: 37.68 g at 3.5 A, 3.7 V)','idle_a','mass_g (1.88 or 1.95 published, variant unclear)']),
 M('bf0802_25000','BETAFPV 0802 25000KV (Air75 II Racing)',25000,[8,2],1.88,None,430,0.45,8.15,[1,1],1.0,'https://betafpv.com/products/0802-brushless-motors-2026',['r_eff_mohm','idle_a','mass_g']),
 M('bf0702se_23000','BETAFPV 0702SE II 23000KV',23000,[7,2],1.45,None,600,0.35,5,[1,1],1.0,'https://betafpv.com/products/0702-ii-brushless-motors',['r_eff_mohm','idle_a','max_a']),
]
def P(id,name,d,pitch,b,m,ct,cp,shaft,src,est): return dict(id=id,name=name,diameter_mm=d,pitch_in=pitch,blades=b,mass_g=m,ct0=ct,cp0=cp,j0=round(0.95*pitch*25.4/d,3),shaft_mm=shaft,source=src,estimate=est+['j0 (0.95 x pitch/diameter, from UIUC DA4052 5x3.75x3 and GWS 5x4.3)'])
props=[
 P('t5147','T-Motor T5147 tri-blade',129.5,4.7,3,4.2,0.205,0.118,5,F60,['mass_g','cp0 (from table current and KV)']),
 P('gf51466','Gemfan 51466 V2 tri-blade',129.5,4.6,3,4.2,0.184,0.098,5,'https://www.getfpv.com/gemfan-hurricane-51466-v2-3-blade-propeller-mck-edition-set-of-4.html ; thrust: '+F60,['cp0 (from table current and KV)']),
 P('hq5x43x3','HQProp 5x4.3x3 V1S',127,4.3,3,3.75,0.172,0.098,5,'https://www.racedayquads.com/products/hq-v1s-5x4-3x3-5-prop-choose-your-color',['ct0','cp0']),
 P('gf5152','Gemfan 5152 bi-blade',129.5,5.2,2,3.7,0.150,0.085,5,'https://www.getfpv.com/gemfan-5152-2-blade-propeller-blue-pc-set-of-4.html',['ct0','cp0','pitch_in (sources conflict: 5.2 or 4.2)']),
 P('gf3016','Gemfan 3016 tri-blade',76.49,1.6,3,1.18,0.192,0.190,1.5,'https://www.getfpv.com/gemfan-hurricane-3016-durable-3-blade-propeller-1-5mm-shaft-set-of-4.html ; thrust: https://www.ligpower.com/product/f1404-kv3800-fpv-motor.html',['cp0 (from table current and KV)']),
 P('gf1614','Gemfan 1614 40 mm tri-blade',40,1.4,3,0.24,0.280,0.160,1.0,'https://betafpv.com/products/gemfan-1614-3-blade-propellers-1-0mm-shaft ; thrust points: https://rcdrone.top/products/0802-brushless-motors-2026',['ct0 (from two thrust/RPM points, prop not named)','cp0']),
 P('hq40ul','HQProp Ultralight 40 mm tri-blade',40,1.0,3,0.25,0.200,0.105,1.0,'https://www.rotorama.com/product/hqprop-ultralight-40mm',['ct0','cp0','shaft_mm']),
 P('gf1610','Gemfan 1610 40 mm bi-blade',40,1.0,2,0.25,0.165,0.085,1.0,'https://www.getfpv.com/propellers/micro-quad-propellers/gemfan-1610-40mm-2-blade-propeller-clear-gray-1mm-shaft.html',['ct0','cp0']),
]
def B(id,name,s,mah,c,m,ir,v,d,src): return dict(id=id,name=name,cells=s,mah=mah,c_rating=c,mass_g=m,ir_mohm_cell=ir,v_max_cell=v,dims_mm=d,source=src,estimate=['ir_mohm_cell'])
batteries=[
 B('cnhl_1100_6s','CNHL Black 1100 6S 100C',6,1100,100,211,3.5,4.2,[75,39.5,35],'https://www.getfpv.com/cnhl-black-series-100c-6s-lipo-battery-1100mah.html'),
 B('rline_1200_6s','Tattu R-Line V5 1200 6S 150C',6,1200,150,197,2.5,4.2,[78,40,34],'https://pyrodrone.com/collections/1000-1500mah/products/tattu-r-line-version-5-0-1200mah-22-2v-150c-6s1p-lipo-battery-xt60'),
 B('cnhl_1300_6s','CNHL Black 1300 6S 100C',6,1300,100,230,3.0,4.2,[76,47,35],'https://www.rotorama.com/product/cnhl-black-series-1300mah-6s-100c-2'),
 B('rline_1400_6s','Tattu R-Line V5 1400 6S 150C',6,1400,150,222,2.2,4.2,[78,39,42],'https://www.progressiverc.com/products/tattu-r-line-v5-6s-1400mah-150c'),
 B('cnhl_1500_4s','CNHL Black 1500 4S 100C',4,1500,100,183,2.8,4.2,[75,37,35],'https://www.racedayquads.com/products/cnhl-black-series-14-8v-4s-1500mah-100c-lipo-battery-xt60'),
 B('tattu_450_3s','Tattu 450 3S 75C',3,450,75,45,10,4.2,[63,16,21],'https://www.getfpv.com/tattu-450mah-3s-75c-lipo-battery-long-size-xt30.html'),
 B('lava2_480_1s','BETAFPV LAVA II 480 1S 95C',1,480,95,12.6,35,4.35,[61,15.5,6],'https://betafpv.com/products/lava-ii-1s-battery'),
 B('lava_550_1s','BETAFPV LAVA 550 1S 75C',1,550,75,14,40,4.35,[68,15.5,6.7],'https://betafpv.com/products/lava-1s-550mah-75c-battery-4pcs'),
]
escs=[
 dict(id='speedybee_f405v4_55a',name='SpeedyBee F405 V4 + BLS 55A stack',amp_per_motor=55,cells=[3,6],mass_g=34,dims_mm=[45,44,16],source='https://oscarliang.com/speedybee-f405-v4/',estimate=[]),
 dict(id='matrix_1s_ii',name='BETAFPV Matrix 1S 5IN1 II',amp_per_motor=12,cells=[1,1],mass_g=4.1,dims_mm=[29,29,5],source='https://betafpv.com/collections/all/products/matrix-1s-5in1-ii-brushless-flight-controller',estimate=['dims_mm']),
 dict(id='generic_3in_35a',name='Generic 35A 3-inch AIO',amp_per_motor=35,cells=[2,4],mass_g=9,dims_mm=[33,33,7],source=None,estimate=['all fields']),
]
drag='x,y for 5-inch: TU Delft M16 fit https://github.com/tudelft/optimal_quad_control_RL'
frames=[
 dict(id='source_one_v5',name='TBS Source One V5',wheelbase_mm=226,mass_g=123.5,arm_thickness_mm=6,arm_width_mm=14,body_mm=[165,45,28],max_prop_mm=131,min_prop_mm=100,max_stator_mm=[25,9],max_battery_g=280,arm_angle_deg=45,ducted=False,props_out=False,battery_pos_mm=[-5,0,52],cda_m2=[0.0062,0.023,0.030],source='https://www.getfpv.com/tbs-source-one-v5-5-frame-kit.html ; '+drag,estimate=['arm_width_mm','body_mm','max_*','battery_pos_mm','cda_m2 z','arm_angle_deg']),
 dict(id='apex5',name='ImpulseRC Apex 5',wheelbase_mm=225,mass_g=125,arm_thickness_mm=5.5,arm_width_mm=13,body_mm=[160,42,28],max_prop_mm=132,min_prop_mm=100,max_stator_mm=[25,9],max_battery_g=280,arm_angle_deg=43,ducted=False,props_out=False,battery_pos_mm=[-5,0,52],cda_m2=[0.0062,0.023,0.030],source='https://www.getfpv.com/impulserc-apex-5-base-frame-kit.html ; '+drag,estimate=['arm_width_mm','body_mm','max_stator_mm','max_battery_g','battery_pos_mm','cda_m2 z','arm_angle_deg']),
 dict(id='air75ii',name='BETAFPV Air75 II frame',wheelbase_mm=75,mass_g=4.0,arm_thickness_mm=2,arm_width_mm=4,body_mm=[34,30,12],max_prop_mm=40.5,min_prop_mm=31,max_stator_mm=[8,3],max_battery_g=18,arm_angle_deg=45,ducted=True,props_out=True,battery_pos_mm=[0,0,-6],cda_m2=[0.0020,0.0020,0.0045],source='https://rcdrone.top/products/air75-ii-brushless-whoop-frame',estimate=['arm_*','body_mm','max_*','battery_pos_mm','cda_m2']),
 dict(id='generic3',name='Generic 3-inch toothpick',wheelbase_mm=140,mass_g=24,arm_thickness_mm=3,arm_width_mm=8,body_mm=[80,34,18],max_prop_mm=77,min_prop_mm=60,max_stator_mm=[16,5],max_battery_g=90,arm_angle_deg=45,ducted=False,props_out=False,battery_pos_mm=[0,0,30],cda_m2=[0.003,0.006,0.010],source=None,estimate=['all fields']),
]
json.dump(dict(motors=motors,props=props,batteries=batteries,escs=escs,frames=frames),open(root+'/components.json','w'),indent=1)
X=lambda n,m,p,d:dict(name=n,mass_g=m,pos_mm=p,dims_mm=d)
quads=[
 dict(id='freestyle5',name='5-inch Freestyle 6S',frame='source_one_v5',motor='f60prov_1950',prop='t5147',battery='cnhl_1300_6s',esc='speedybee_f405v4_55a',camera_tilt_deg=25,
  extras=[X('camera',9,[68,0,16],[20,19,19]),X('vtx',12,[-45,0,14],[30,30,8]),X('antennas_receiver',8,[-85,0,20],[30,10,40]),X('capacitor_wires_screws',28,[-20,0,8],[60,30,12])],cli=[],
  estimate=['extras (masses and positions)','camera_tilt_deg']),
 dict(id='air75',name='BETAFPV Air75 II Freestyle',frame='air75ii',motor='bf0802_22000',prop='gf1614',battery='lava2_480_1s',esc='matrix_1s_ii',camera_tilt_deg=25,
  extras=[X('canopy_camera_wires',4.72,[6,0,14],[26,22,16])],cli=['set yaw_motors_reversed = ON'],
  source='Dry weight 21.3 g, 0802 22000KV, GF1614, 75 mm: https://betafpv.com/products/air75-ii-brushless-whoop-quadcopter',
  estimate=['canopy_camera_wires mass is the remainder that brings dry weight to the published 21.3 g']),
 dict(id='light3',name='3-inch Toothpick 3S',frame='generic3',motor='f1404_3800',prop='gf3016',battery='tattu_450_3s',esc='generic_3in_35a',camera_tilt_deg=25,
  extras=[X('camera_vtx',9,[28,0,12],[20,19,19])],cli=[],estimate=['frame, ESC and extras']),
]
json.dump(dict(quads=quads),open(root+'/quads.json','w'),indent=1)

# ---- maps ----
def ring(n,rx,ry,z):
    out=[]
    for i in range(n):
        a=2*math.pi*i/n; x,y=rx*math.cos(a),ry*math.sin(a); out.append(dict(center=[round(x,2),round(y,2),z(i)],yaw_deg=round(math.degrees(math.atan2(ry*math.cos(a),-rx*math.sin(a))),1),width=2.2,height=2.2))
    return out
g=ring(10,38,20,lambda i:[1.6,1.6,3.2,1.6,1.6,1.6,4.2,1.6,2.4,1.6][i]); g[0]['lap']=True; g[0]['color']=[40,170,90]
race=dict(id='race',name='Racing course',size=90,spawn=[38,-14,0],spawn_yaw_deg=90,ground=[84,110,78],gates=g,
 poles=[dict(base=[x,y,0],radius=0.08,height=3.5) for x,y in((30,6),(12,24),(-12,24),(-30,8),(-30,-8),(12,-24))],
 boxes=[dict(center=[0,0,0.6],size=[14,5,1.2],color=[120,120,130]),dict(center=[0,34,1.5],size=[50,1,3],color=[100,105,120])])
W=[170,170,175]
tunnel=[dict(center=[0,-22,3.1],size=[16,3.4,0.2],color=W),dict(center=[0,-23.7,1.5],size=[16,0.2,3],color=W),dict(center=[0,-20.3,1.5],size=[16,0.2,3],color=W)]
park=dict(id='park',name='Freestyle park',size=120,spawn=[-30,0,0],spawn_yaw_deg=0,ground=[88,122,80],
 gates=[dict(center=[-12,0,2],yaw_deg=0,width=2.5,height=2.5,lap=True,color=[40,170,90]),dict(center=[6,14,5],yaw_deg=60,width=2,height=2),dict(center=[24,20,2],yaw_deg=0,width=2.5,height=2.5),dict(center=[34,0,7],yaw_deg=-90,width=2.5,height=2.5),dict(center=[10,-22,1.5],yaw_deg=180,width=2.8,height=2.6)],
 poles=[dict(base=[x,y,0],radius=0.12,height=h) for x,y,h in((-5,8,8),(0,8,8),(5,8,8),(15,-8,12),(20,-12,12),(40,20,15))],
 boxes=tunnel+[dict(center=[30,-20,6],size=[10,10,12],color=[150,140,130]),dict(center=[30,-20,12.5],size=[4,4,1],color=[120,110,105]),dict(center=[-10,30,2.5],size=[12,6,5],color=[140,95,80]),dict(center=[45,-5,4],size=[0.6,20,0.6],color=[190,170,60]),dict(center=[45,-15,2],size=[0.6,0.6,4],color=[190,170,60]),dict(center=[45,5,2],size=[0.6,0.6,4],color=[190,170,60]),dict(center=[-20,-18,0.75],size=[8,8,1.5],yaw_deg=30,color=[130,130,150])])
opn=dict(id='open',name='Open field',size=400,spawn=[0,0,0],spawn_yaw_deg=90,ground=[96,128,84],gates=[],
 poles=[dict(base=[60,60,0],radius=1.5,height=40,color=[180,180,185]),dict(base=[-120,40,0],radius=0.6,height=25)],
 boxes=[dict(center=[0,90,10],size=[24,16,20],color=[150,145,140]),dict(center=[-70,120,5],size=[40,20,10],color=[135,100,85]),dict(center=[110,-60,3],size=[60,30,6],yaw_deg=20,color=[120,125,140]),dict(center=[-90,-90,15],size=[8,8,30],color=[160,150,130]),dict(center=[20,-100,1],size=[80,3,2],color=[110,110,110])])
for m in(race,park,opn): json.dump(m,open(f"{root}/maps/{m['id']}.json",'w'),indent=1)
