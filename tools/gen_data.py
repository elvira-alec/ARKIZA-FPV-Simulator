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
def loop(pts):  # headings along a closed course
    n=len(pts); return [round(math.degrees(math.atan2(pts[(i+1)%n][1]-pts[i-1][1],pts[(i+1)%n][0]-pts[i-1][0])),1) for i in range(n)]
def flat(x,y,r,z,blend=14): return dict(type='flat',x=x,y=y,r=r,z=z,blend=blend)
def prop(t,x,y,yaw=0,**k): return dict(type=t,at=[round(x,2),round(y,2)],yaw_deg=yaw,**k)
def green(scale=1): return [dict(types=['grass','grass','grass','pebble'],count=int(2600*scale),small=True,path_gap=0.1,min_up=0.75),dict(types=['flower'],count=int(500*scale),small=True,cluster=0.6),dict(types=['bush'],count=int(110*scale),gap=2)]

# Alpine Valley: ten natural and farm-built gates around a valley floor
R=[1,1.12,.86,1.08,1.02,1,1.05,.84,1.14,.92]
pts=[(round(66*R[i]*math.cos(2*math.pi*i/10),1),round(46*R[i]*math.sin(2*math.pi*i/10),1)) for i in range(10)]
yaw=loop(pts); yaw[5]=-90
z=[3,5,8,11,6,0,3,7,10,6]
kind=[dict(type='timber_gate',variant=1,width=5.5,height=3.6,clear=6),dict(type='log',width=5.5,height=3.2,clear=8),dict(type='barn',width=5,height=3.8,length=12,clear=11),dict(type='rock_arch',width=5.5,height=4.4,clear=9),
 dict(type='ruin_arch',width=4.6,height=4.4,clear=9),dict(type='bridge',width=6.5,height=4.6,clear=9,z=-1.2),dict(type='tunnel',width=5,height=4,length=16,clear=13),dict(type='timber_gate',width=5,height=3.4,clear=6),
 dict(type='rock_arch',width=5,height=4.6,clear=9,seed=77),dict(type='ruin_arch',width=5,height=4,clear=9,seed=78)]
race=dict(id='race',name='Alpine Valley',size=120,spawn=[round(pts[0][0]+1,1),-17],spawn_yaw_deg=93,water_z=-1.2,
 theme=dict(sky_top=[64,124,196],sky_low=[176,208,232],fog=[190,212,228],water=[62,134,160],peak=[104,126,152],sun=[-.55,-.45,.62],fog_dist=620,peaks=1.15),
 terrain=dict(seed=11,cell=4,extent=248,amplitude=3.2,scale=48,base=3,edge_height=78,snow_z=44,features=
  [dict(type='hill',x=6,y=6,r=34,h=7),dict(type='hill',x=95,y=80,r=45,h=14),dict(type='hill',x=30,y=-95,r=50,h=12)]+[flat(p[0],p[1],8,z[i],15) for i,p in enumerate(pts) if i!=5]+[flat(67,-17,6,3,10),flat(-84,-98,22,-4,18),flat(8,-8,15,6,10)]),
 lines=[dict(type='path',points=pts,closed=True,width=3.4),dict(type='river',points=[[-74,248],[-78,120],[-68,60],[-66,24],[-66,0],[-66,-24],[-72,-60],[-84,-98],[-70,-150],[-90,-248]],width=9,depth=-2.8)],
 gates=[dict(at=[pts[i][0],pts[i][1]],yaw_deg=yaw[i],**kind[i]) for i in range(10)],
 props=[prop('house',2,-2,20,variant=1,clear=8),prop('silo',14,2,clear=4),prop('silo',18.4,3,clear=4),prop('water_tower',-9,-14,30,clear=5),prop('windmill',16,-18,200,clear=8),prop('well',-3,-13,clear=3),
  *[prop('hay',24+3.4*(i%3)+i*.3,-4+2.6*(i//3),40*i,clear=2) for i in range(7)],*[prop('fence',x,y,a,length=16,clear=3) for x,y,a in((-6,12,10),(10,14.5,8),(30,8,-60),(32,-14,80),(-20,-4,85),(-18,-20,100))],
  prop('frame_barn',-28,14,25,clear=9),prop('gap_wall',40,-22,70,clear=7),prop('lookout',-34,-22,15,clear=5),prop('ruin_house',36,18,-20,clear=8),prop('aqueduct',-10,84,95,length=8,clear=14),prop('abbey',96,-52,35,clear=17),prop('bando',-104,40,80,clear=17),prop('boat',-80,-92,40,z=-1.2,clear=1),prop('dock',-62,-98,180,z=-0.6,length=12,clear=4),prop('house',-46,-104,60,variant=4,clear=8),prop('crag',-20,58,clear=5),prop('crag',84,34,clear=5,scale=1.3),prop('crag',40,-70,clear=5,scale=1.2)],
 scatter=[dict(types=['ruin_house','frame_barn','gap_wall','lookout','pavilion','henge'],count=9,gap=24,path_gap=11,footprint=5,radius=112),dict(types=['pine'],count=330,gap=3.2,path_gap=4,cluster=.45,radius=200,min_up=.7,max_z=60,scale=1.15),dict(types=['birch','oak'],count=70,gap=6,path_gap=4,radius=115),dict(types=['rock'],count=90,gap=3,path_gap=2,radius=170,min_up=.6),dict(types=['stump'],count=16,path_gap=2,radius=100)]+green())

# Castle Ruins: autumn, a walled hill, a village and a river
cx,cy=22,12
wall=lambda x,y,a,L,**k: prop('castle_wall',x,y,a,length=L,height=5,clear=4,**k)
park=dict(id='park',name='Castle Ruins',size=135,spawn=[-62,8],spawn_yaw_deg=2,water_z=-1.5,
 theme=dict(sky_top=[96,128,176],sky_low=[244,206,164],fog=[232,208,184],water=[92,126,134],peak=[142,122,132],sun=[-.72,.42,.42],fog_dist=560,peaks=.75),
 terrain=dict(seed=23,cell=4,extent=260,amplitude=3.5,scale=52,base=3,edge_height=34,palette=dict(grass=[142,146,70],grass2=[176,156,78],rock=[140,126,112],dirt=[164,132,98],sand=[196,176,134]),features=
  [flat(cx,cy,37,11,17),flat(-62,8,8,3),flat(-52,-52,24,4,16),flat(34,-72,14,2),flat(-10,72,12,6),dict(type='hill',x=-88,y=-88,r=40,h=12),dict(type='hill',x=-70,y=80,r=50,h=16),dict(type='hill',x=100,y=95,r=45,h=20)]),
 lines=[dict(type='path',points=[[-62,8],[-40,9],[-20,12],[-2,12],[22,12],[22,-14],[28,-40],[6,-60],[-24,-54],[-52,-50],[-80,-44]],width=3.6),dict(type='river',points=[[95,260],[88,140],[86,60],[92,0],[86,-50],[100,-130],[90,-260]],width=11,depth=-3.6)],
 gates=[prop('castle_gate',cx-24,cy,0,width=5,height=4.8,clear=9),prop('ruin_arch',cx,cy-24,-90,width=4.8,height=4.2,clear=9),prop('tunnel',34,-72,0,width=5,height=4,length=16,clear=13),prop('bridge',91,0,90,width=7,height=5,z=-1.5,clear=10),prop('rock_arch',-10,72,190,width=5.5,height=4.6,variant=1,clear=9)],
 props=[wall(cx-24,cy+13.2,0,14),wall(cx-24,cy-13.2,0,14),wall(cx,cy+24,90,42),wall(cx-14.8,cy-24,90,13),wall(cx+14.8,cy-24,90,13),wall(cx+24,cy+14,0,14),wall(cx+24,cy-17,0,8),
  prop('tower',cx-24,cy+24,height=10,clear=6),prop('tower',cx-24,cy-24,height=10,clear=6),prop('tower',cx+24,cy+24,height=14,clear=6),prop('tower',cx+24,cy-24,height=7,variant=1,clear=6),prop('tower',cx+9,cy+12,height=17,scale=1.25,clear=7),
  prop('ruin_arch',cx-9,cy+13,0,width=4,height=4,clear=7),prop('ruin_arch',cx+16,cy-6,90,width=4,height=5.5,clear=7),prop('well',cx-8,cy-9,clear=3),prop('crag',cx+27,cy+1,scale=.6,clear=3),
  *[prop('house',x,y,a,variant=v,clear=8) for x,y,a,v in((-40,-42,175,1),(-55,-39,185,2),(-68,-37,200,3),(-38,-64,10,4),(-54,-63,-5,1),(-70,-58,-15,2))],prop('well',-62,-49,clear=3),prop('windmill',-88,-88,40,clear=8),prop('water_tower',-26,-70,clear=5),
  *[prop('fence',x,y,a,length=14,clear=3) for x,y,a in((-20,-42,80),(-46,-76,5),(-62,-74,-8),(-30,24,30),(-44,-6,100))],*[prop('hay',-20+3*(i%3),-30+2.8*(i//3),33*i,clear=2) for i in range(6)],prop('bando',-20,-104,12,clear=17),prop('abbey',58,86,60,clear=17),prop('aqueduct',-18,46,100,length=9,clear=12),prop('ruin_house',-98,-34,30,clear=8),prop('ruin_house',-96,-8,-15,clear=8),prop('pavilion',cx-9,cy-14,clear=4,scale=.7),prop('gap_wall',cx+14,cy+2,20,clear=5),prop('flag',-58,14,clear=1),prop('flag',-58,2,variant=1,clear=1),
  *[prop('crag',x,y,0,scale=s,variant=1,clear=5) for x,y,s in((70,60,1.3),(64,-34,1.2),(-30,96,1.5),(10,-104,1.4))]],
 scatter=[dict(types=['ruin_house','gap_wall','ruin_house','lookout','frame_barn','henge'],count=11,gap=24,path_gap=10,footprint=5,radius=125),dict(types=['autumn','autumn','birch_gold'],count=230,gap=4.5,path_gap=4,cluster=.42,radius=190,min_up=.75),dict(types=['pine'],count=70,gap=4,path_gap=6,cluster=.4,radius=200),dict(types=['rock'],count=90,gap=3,radius=170,min_up=.6),dict(types=['stump'],count=18,radius=110),dict(types=['bush_autumn'],count=130,gap=2),dict(types=['grass_dry','grass_dry','grass','pebble'],count=2600,small=True,path_gap=.1)])

# Lighthouse Island: long lines, beaches, a mountain and a fishing village
opn=dict(id='open',name='Lighthouse Island',size=420,spawn=[-20,-40],spawn_yaw_deg=60,water_z=0,
 theme=dict(sky_top=[40,120,200],sky_low=[178,222,240],fog=[186,220,236],water=[36,142,172],peak=[120,150,176],sun=[.5,-.4,.68],fog_dist=1000,peaks=0),
 terrain=dict(seed=5,cell=8,extent=640,amplitude=7,scale=120,base=9,edge_height=-60,sand_above=3,snow_z=95,features=
  [dict(type='hill',x=130,y=150,r=190,h=78),dict(type='hill',x=60,y=210,r=110,h=34),dict(type='hill',x=-170,y=140,r=130,h=30),dict(type='hill',x=60,y=-270,r=170,h=-34),dict(type='hill',x=-330,y=40,r=150,h=-26),dict(type='hill',x=330,y=-120,r=140,h=-28),
   flat(-20,-40,14,10,26),flat(-60,-130,42,6,40),flat(-250,-210,22,17,34),flat(170,-150,24,9,26)]),
 lines=[dict(type='path',points=[[-250,-205],[-190,-180],[-120,-150],[-60,-125],[-20,-40],[30,30],[60,90],[110,110]],width=9)],gates=[],
 props=[prop('bando',-150,-60,30,scale=1.2,clear=22),prop('bando',240,30,-20,scale=1.2,clear=22),prop('abbey',-10,130,70,scale=1.2,clear=22),prop('shipwreck',-8,-214,25,z=-.4,clear=12),prop('aqueduct',60,-70,-40,length=14,scale=1.2,clear=24),prop('henge',-205,150,clear=11),prop('lighthouse',-250,-212,60,scale=1.5,clear=14),prop('house',-232,-196,30,variant=1,clear=9),*[prop('house',x,y,a,clear=9) for x,y,a in((-84,-112,190),(-68,-106,185),(-46,-104,170),(-88,-140,20),(-70,-146,5),(-52,-148,-5),(-32,-138,-20))],prop('windmill',-100,-92,240,clear=9),prop('well',-62,-126,clear=3),prop('water_tower',-34,-112,clear=5),
  prop('dock',-40,-176,-75,z=1.1,length=30,clear=6),prop('boat',-30,-200,20,z=0,clear=2),prop('boat',-18,-190,70,z=0,clear=2),prop('boat',-52,-206,120,z=0,scale=1.3,clear=2),prop('boat',40,-260,200,z=0,scale=1.6,clear=2),
  prop('rock_arch',60,-300,20,width=9,height=8,z=-3,scale=2.2,variant=1,clear=20),prop('rock_arch',370,-150,100,width=8,height=7,z=-3,scale=2.4,variant=1,clear=20),prop('rock_arch',30,60,45,width=9,height=8,scale=1.4,clear=16),
  *[prop('crag',x,y,0,z=-3,scale=s,variant=1,clear=8) for x,y,s in((90,-320,4),(20,-340,3),(130,-290,2.6),(400,-90,4.5),(350,-210,3.2),(-360,20,4),(-390,80,3))],
  *[prop('crag',x,y,0,scale=s,clear=8) for x,y,s in((90,70,2.4),(160,60,2.8),(210,130,3),(-140,90,2.4),(40,150,2.6),(-190,190,2.6))],prop('tower',130,150,height=13,variant=1,scale=1.4,clear=10),prop('castle_wall',142,150,90,length=16,clear=6),
  prop('barn',170,-150,20,width=6,height=4.6,length=16,clear=14),prop('silo',186,-138,clear=4),prop('silo',191,-136,clear=4),*[prop('hay',150+5*(i%4),-172+4*(i//4),50*i,clear=2) for i in range(11)],*[prop('fence',170+a,-184+b,c,length=26,clear=3) for a,b,c in((0,0,0),(28,0,0),(43,16,90),(43,44,90))],
  *[prop('bridge',-120+0*i,20,90,width=8,height=7,clear=12) for i in range(1)]],
 scatter=[dict(types=['ruin_house','gap_wall','lookout','frame_barn','pavilion','henge','ruin_house','abbey','bando'],count=34,gap=48,path_gap=14,footprint=9,radius=330),dict(types=['palm'],count=150,gap=6,max_z=5.5,radius=430,min_up=.85,scale=1.15),dict(types=['oak','oak','birch'],count=230,gap=7,cluster=.5,radius=360,path_gap=4,max_z=34,scale=1.25),dict(types=['pine'],count=330,gap=5,cluster=.5,radius=330,path_gap=4,min_up=.72,scale=1.5),dict(types=['rock'],count=160,gap=4,radius=430,min_up=.5,scale=1.6),dict(types=['bush'],count=200,gap=3,radius=350,scale=1.4),dict(types=['grass','grass','flower'],count=3000,radius=200,small=True)])
for m in(race,park,opn): json.dump(m,open(f"{root}/maps/{m['id']}.json",'w'),separators=(',',':'))
