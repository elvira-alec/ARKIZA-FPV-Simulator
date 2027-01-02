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
def P(id,name,d,pitch,b,m,ct,cp,shaft,src,est): return dict(id=id,name=name,diameter_mm=d,pitch_in=pitch,blades=b,mass_g=m,ct0=ct,cp0=cp,j0=round(0.13+0.80*pitch*25.4/d,3),shaft_mm=shaft,source=src,estimate=est+['j0 (0.13 + 0.80 x pitch/diameter, line through the four UIUC DA4052 5-inch props)'])
props=[
 P('t5147','T-Motor T5147 tri-blade',129.5,4.7,3,4.2,0.205,0.118,5,F60,['mass_g','cp0 (from table current and KV)']),
 P('gf51466','Gemfan 51466 V2 tri-blade',129.5,4.6,3,4.2,0.184,0.098,5,'https://www.getfpv.com/gemfan-hurricane-51466-v2-3-blade-propeller-mck-edition-set-of-4.html ; thrust: '+F60,['cp0 (from table current and KV)']),
 P('hq5x43x3','HQProp 5x4.3x3 V1S',127,4.3,3,3.75,0.172,0.098,5,'https://www.racedayquads.com/products/hq-v1s-5x4-3x3-5-prop-choose-your-color',['ct0','cp0']),
 P('gf5152','Gemfan 5152 bi-blade',129.5,5.2,2,3.7,0.150,0.085,5,'https://www.getfpv.com/gemfan-5152-2-blade-propeller-blue-pc-set-of-4.html',['ct0','cp0','pitch_in (sources conflict: 5.2 or 4.2)']),
 P('gf3016','Gemfan 3016 tri-blade',76.49,1.6,3,1.18,0.192,0.190,1.5,'https://www.getfpv.com/gemfan-hurricane-3016-durable-3-blade-propeller-1-5mm-shaft-set-of-4.html ; thrust: https://www.ligpower.com/product/f1404-kv3800-fpv-motor.html',['cp0 (from table current and KV)']),
 P('gf1614','Gemfan 1614 40 mm tri-blade',40,1.4,3,0.24,0.280,0.160,1.0,'https://betafpv.com/products/gemfan-1614-3-blade-propellers-1-0mm-shaft ; thrust points: https://rcdrone.top/products/0802-brushless-motors-2026',['ct0 (from two thrust/RPM points, prop not named)','cp0']),
 P('hq40ul','HQProp Ultralight 40 mm tri-blade',40,1.0,3,0.25,0.200,0.105,1.0,'https://www.rotorama.com/product/hqprop-ultralight-40mm',['ct0','cp0','shaft_mm']),
 P('gf1610','Gemfan 1610 40 mm bi-blade',40,1.0,2,0.25,0.200,0.085,1.0,'https://www.getfpv.com/propellers/micro-quad-propellers/gemfan-1610-40mm-2-blade-propeller-clear-gray-1mm-shaft.html',['ct0','cp0']),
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
 dict(id='source_one_v5',name='TBS Source One V5',wheelbase_mm=226,mass_g=123.5,arm_thickness_mm=6,arm_width_mm=14,body_mm=[165,45,28],max_prop_mm=131,min_prop_mm=100,max_stator_mm=[25,9],max_battery_g=280,arm_angle_deg=45,ducted=False,props_out=False,battery_pos_mm=[-5,0,52],cda_m2=[0.0062,0.023,0.019],inertia_factor=1.15,source='https://www.getfpv.com/tbs-source-one-v5-5-frame-kit.html ; '+drag,estimate=['arm_width_mm','body_mm','max_*','battery_pos_mm','cda_m2 z','arm_angle_deg']),
 dict(id='source_one_v6',name='TBS Source One V6',wheelbase_mm=239.9,mass_g=128,arm_thickness_mm=6,arm_width_mm=14,body_mm=[165,45,28],max_prop_mm=135,min_prop_mm=100,max_stator_mm=[25,9],max_battery_g=280,arm_angle_deg=50,ducted=False,props_out=False,battery_pos_mm=[-5,0,48],cda_m2=[0.0062,0.023,0.019],inertia_factor=1.15,source='https://github.com/tbs-trappy/source_one (So1-V6-2025-AUG-19.dxf: wheelbase, arm angle, plate thickness, standoffs) ; '+drag,estimate=['mass_g','arm_width_mm','max_*','battery_pos_mm','cda_m2 z']),
 dict(id='apex5',name='ImpulseRC Apex 5',wheelbase_mm=225,mass_g=125,arm_thickness_mm=5.5,arm_width_mm=13,body_mm=[160,42,28],max_prop_mm=132,min_prop_mm=100,max_stator_mm=[25,9],max_battery_g=280,arm_angle_deg=43,ducted=False,props_out=False,battery_pos_mm=[-5,0,52],cda_m2=[0.0062,0.023,0.019],inertia_factor=1.15,source='https://www.getfpv.com/impulserc-apex-5-base-frame-kit.html ; '+drag,estimate=['arm_width_mm','body_mm','max_stator_mm','max_battery_g','battery_pos_mm','cda_m2 z','arm_angle_deg']),
 dict(id='air75ii',name='BETAFPV Air75 II frame',wheelbase_mm=75,mass_g=4.0,arm_thickness_mm=2,arm_width_mm=4,body_mm=[34,30,12],max_prop_mm=40.5,min_prop_mm=31,max_stator_mm=[8,3],max_battery_g=18,arm_angle_deg=45,ducted=True,props_out=True,battery_pos_mm=[0,0,-6],cda_m2=[0.0034,0.0034,0.0030],source='https://rcdrone.top/products/air75-ii-brushless-whoop-frame',estimate=['arm_*','body_mm','max_*','battery_pos_mm','cda_m2']),
 dict(id='generic3',name='Generic 3-inch toothpick',wheelbase_mm=140,mass_g=24,arm_thickness_mm=3,arm_width_mm=8,body_mm=[80,34,18],max_prop_mm=77,min_prop_mm=60,max_stator_mm=[16,5],max_battery_g=90,arm_angle_deg=45,ducted=False,props_out=False,battery_pos_mm=[0,0,30],cda_m2=[0.003,0.006,0.0066],source=None,estimate=['all fields']),
]
# The drones of the game: numbers from the tables of the makers, see docs/blackbox.md
motors.append(dict(id='speedx2_2207e_1960',name='GEPRC SPEEDX2 2207E 1960KV',kv=1960,stator_mm=[22, 7],mass_g=33,r_mohm=69.85,r_eff_mohm=199,idle_a=1.3,max_a=44.57,cells=[4, 6],shaft_mm=5,source='https://geprc.com/product/geprc-vapor-x5-hd-o3-freestyle-fpv-drone/ ; maker table of this motor: figures in https://github.com/lxfry/Quadcopter_Drone (Report/LateX)',estimate=['mass_g (34.5 g published with 150 mm wire)', 'r_eff_mohm (2.85 x winding resistance, the table has no RPM)', 'idle_a']))
motors.append(dict(id='aether_1505_4000',name='Aether 1505 4000KV',kv=4000,stator_mm=[15, 5],mass_g=12.5,r_mohm=104,r_eff_mohm=270,idle_a=0.7,max_a=20.1,cells=[3, 4],shaft_mm=1.5,source='https://www.rotorama.com/product/deepspace-aether-1505-4000kv ; maker table of this motor and propeller with RPM: picture in https://github.com/momir64/FlightForge (predlog_projekta/motors/images)',estimate=['mass_g (12.2 to 12.7 g published)']))
props.append(dict(id='gf5136',name='Gemfan 5136 tri-blade',diameter_mm=129.5,pitch_in=3.6,blades=3,mass_g=4.2,ct0=0.142,cp0=0.103,j0=0.695,shaft_mm=5,source='https://geprc.com/product/geprc-vapor-x5-hd-o3-freestyle-fpv-drone/ ; thrust and power on the SPEEDX2 2207E 1960KV: maker table of this motor: figures in https://github.com/lxfry/Quadcopter_Drone (Report/LateX)',estimate=['mass_g', 'ct0, cp0 depend on the estimated r_eff_mohm of that motor, thrust and power do not', 'j0 (0.13 + 0.80 x pitch/diameter)']))
props.append(dict(id='hqt3x3x3',name='HQProp T3x3x3',diameter_mm=76.2,pitch_in=3,blades=3,mass_g=1.6,ct0=0.273,cp0=0.194,j0=0.93,shaft_mm=1.5,source='https://oscarliang.com/deepspace-seeker3/ ; maker table of this motor and propeller with RPM: picture in https://github.com/momir64/FlightForge (predlog_projekta/motors/images)',estimate=['mass_g', 'j0 (0.13 + 0.80 x pitch/diameter)']))
batteries.append(dict(id='lipo_650_4s',name='4S 650 95C',cells=4,mah=650,c_rating=95,mass_g=72,ir_mohm_cell=8,v_max_cell=4.2,dims_mm=[58, 30, 27],source='https://oscarliang.com/deepspace-seeker3/',estimate=['everything except cells and mAh (recommended by the maker: 4S 650 to 850)']))
escs.append(dict(id='taker_h60_60a',name='GEPRC F722 V2 + TAKER H60 60A',amp_per_motor=60,cells=[3, 6],mass_g=24.4,dims_mm=[45, 44, 16],source='https://geprc.com/product/geprc-vapor-x5-hd-o3-freestyle-fpv-drone/',estimate=['mass_g', 'dims_mm']))
escs.append(dict(id='hakrc_f722_40a',name='HAKRC F722 + BLHeli_32 40A',amp_per_motor=40,cells=[2, 4],mass_g=17,dims_mm=[33, 33, 7],source='https://oscarliang.com/deepspace-seeker3/',estimate=['mass_g', 'dims_mm']))
frames.append(dict(id='vapor_x5',name='GEPRC Vapor X5',wheelbase_mm=230,mass_g=206,arm_thickness_mm=5,arm_width_mm=13,body_mm=[165, 36, 32],max_prop_mm=133,min_prop_mm=100,max_stator_mm=[25, 9],max_battery_g=280,arm_angle_deg=51.6,ducted=False,props_out=False,battery_pos_mm=[-10, 0, 48],cda_m2=[0.0062, 0.023, 0.019],source="https://geprc.com/product/gep-vapor-x-o4-pro-frame/ (wheelbase, thicknesses, 206 g with all printed parts); arm angle measured in the maker's picture from above",estimate=['arm_width_mm', 'max_*', 'battery_pos_mm', 'cda_m2 (as for the Source One)', 'inertia_factor (from the log of a Mark4 5-inch, same class)'],inertia_factor=1.15))
frames.append(dict(id='seeker3',name='DeepSpace Seeker3',wheelbase_mm=139,mass_g=50.4,arm_thickness_mm=3.5,arm_width_mm=7.5,body_mm=[125, 30, 28],max_prop_mm=77,min_prop_mm=60,max_stator_mm=[16, 5],max_battery_g=110,arm_angle_deg=52.2,ducted=False,props_out=False,battery_pos_mm=[-10, 0, 42],cda_m2=[0.003, 0.006, 0.0066],source='https://oscarliang.com/deepspace-seeker3/ (wheelbase, arms, plates); arm angle measured in the picture from below',estimate=['mass_g', 'cda_m2', 'max_*', 'battery_pos_mm']))
# More real parts for the same frames: maker's or shop's figures, the rest is marked as an estimate.
G='https://www.getfpv.com/'
motors+=[
 M('f1404_4600','T-Motor F1404 4600KV',4600,[14,4],9.3,138,246,0.6,20,[3,4],1.5,G+'t-motor-f1404-3800kv-4600kv-motor.html',['r_eff_mohm (from the 3800KV one, with 1/KV^2)','shaft_mm']),
 M('f1507_3800','T-Motor F1507 3800KV',3800,[15,7],14.8,81,211,0.9,20,[3,4],1.5,G+'t-motor-f1507-v1-2700kv-3800kv-motor-cinewhoop-version.html',['r_eff_mohm (2.6 x DC, as measured for the 1505)','shaft_mm','r_mohm, idle_a (other listings differ)']),
]
def E(id,name,d,pitch,m,shaft,src):  # thrust and power between those of measured props of the same size, by pitch
    if d>100: ct,cp=.142+.042*(pitch-3.6),.103+.008*(pitch-3.6)
    else: ct,cp=.192+.058*(pitch-1.6),.190+.003*(pitch-1.6)
    return P(id,name,d,pitch,3,m,round(ct,3),round(cp,3),shaft,src,['ct0, cp0 (from measured props of this size, by pitch)'])
props+=[
 E('hq51x46x3','HQProp DP 5.1x4.6x3',129.5,4.6,4.8,5,G+'hqprop-dp-5-1x4-6x3-propeller-set-of-4-light-teal.html'),
 E('hq51x43x3','HQProp BMS 5.1x4.3x3 racing',129.5,4.3,4.26,5,G+'hqprop-bms-5-1x4-3x3-3-blade-racing-propeller-set-of-4-polycarbonate.html'),
 E('hqj40','HQProp Juicy J40 5.1x4x3',129.5,4.0,3.4,5,G+'hqprop-juicy-j40-5-1x4x3-propeller-set-of-4.html'),
 E('hqt3x15x3','HQProp T3x1.5x3',76.2,1.5,1.13,1.5,G+'propellers/mini-quad-propellers/hqprop-t3x1-5x3-propeller-set-of-4.html'),
 E('hqt3x18x3','HQProp T3x1.8x3',76.2,1.8,1.2,1.5,G+'propellers/micro-quad-propellers/hqprop-3x1-8x3-1-5mm-3-blade-propeller-yellow-pink-set-of-4.html'),
 E('hqt3x25x3','HQProp T3x2.5x3',76.2,2.5,1.35,1.5,G+'hqprop-t3x2-5x3-propeller-set-of-4.html'),
]
batteries+=[
 B('rline_650_4s','Tattu R-Line 650 4S 95C',4,650,95,82,7,4.2,[61,31,25],'https://www.adorama.com/ta6504s1pt30.html'),
 B('lava2_580_4s','BETAFPV LAVA II 580 4S 95C',4,580,95,55,8,4.2,[58,30,20],'https://betafpv.com/collections/batteries/products/lava-ii-4s-battery'),
 B('lava2_680_4s','BETAFPV LAVA II 680 4S 95C',4,680,95,64.2,10,4.2,[60,30,22],'https://betafpv.com/collections/batteries/products/lava-ii-4s-battery'),
 B('lava_850_4s','BETAFPV LAVA 850 4S 100C',4,850,100,98,5.5,4.2,[58,30,30],'https://betafpv.com/products/lava-series-4s-850mah-lipo-battery'),
 B('bt20_450_1s','BETAFPV BT2.0 450 1S 30C',1,450,30,12.7,55,4.35,[62,15.5,6.7],'https://betafpv.com/products/bt2-0-450mah-1s-30c-battery-4pcs'),
 B('bt20_300_1s','BETAFPV BT2.0 300 1S 30C',1,300,30,8.28,80,4.35,[67.3,11.8,6.1],'https://betafpv.com/collections/bfcm2026/products/bt2-0-300mah-1s-30c-battery-8pcs'),
]
# Meteor75 Pro. Bench values: the maker's load curve of the 1102 (2026) with the 1811, read by the authors of Propwash FPV
# (docs/design/realism/calibration.md, MIT): 0.11 ohm motor, 0.05 ohm ESC, ct 0.196, cp 0.17.
M75='https://oscarliang.com/betafpv-meteor75-pro-whoop-analog/'
O4W='https://oscarliang.com/betafpv-meteor75-pro-dji-o4-wide/'
PW='https://github.com/lardtom/propwash-fpv (docs/design/realism/calibration.md)'
motors+=[
 M('bf1102_22000','BETAFPV 1102 22000KV',22000,[11,2],2.79,None,146,0.6,10.1,[1,1],1.5,'https://betafpv.com/products/1102-13500kv-brushless-motors ; resistance: '+PW,['r_eff_mohm (from the 21000KV one, with 1/KV^2)','idle_a','max_a (from the 21000KV one, with KV^2)']),
 M('bf1102_21000','BETAFPV 1102 21000KV (2026)',21000,[11,2],2.85,None,160,0.55,9.2,[1,1],1.5,'https://betafpv.com/products/1102-brushless-motors-2026 ; resistance: '+PW,['idle_a']),
 M('bf1102_18000','BETAFPV 1102 18000KV',18000,[11,2],2.95,None,218,0.5,7.9,[1,1],1.5,'https://betafpv.com/products/1102-13500kv-brushless-motors',['r_eff_mohm (from the 21000KV one, with 1/KV^2)','idle_a','max_a']),
]
props+=[
 P('gf45x3','Gemfan 45 mm tri-blade',45,1.5,3,0.43,0.205,0.180,1.5,'https://www.getfpv.com/gemfan-45mm-3-blade-polycarbonate-propeller-set-of-8-1mm-1-5mm.html',['ct0, cp0 (from the 1811, a little more for its steeper pitch)']),
 P('gf1811','Gemfan 1811 45 mm tri-blade',45,1.1,3,0.32,0.196,0.170,1.5,'https://betafpv.com/products/gemfan-1811-3-blade-propellers-1-5mm-shaft ; thrust and power: '+PW,['pitch_in (from the name, shops write 1.8)']),
 P('gf45x2','Gemfan 45 mm bi-blade',45,1.5,2,0.30,0.150,0.125,1.5,M75,['mass_g','pitch_in','ct0','cp0']),
]
batteries+=[
 B('lava2_580_1s','BETAFPV LAVA II 580 1S 95C',1,580,95,14.1,20,4.35,[69,16,6.3],O4W),
 B('lava2_680_1s','BETAFPV LAVA II 680 1S 95C',1,680,95,16.3,17,4.35,[79,16,6.3],O4W),
]
frames.append(dict(id='meteor75pro',name='BETAFPV Meteor75 Pro frame',wheelbase_mm=80.8,mass_g=7.73,arm_thickness_mm=2,arm_width_mm=4,body_mm=[36,32,13],max_prop_mm=45.5,min_prop_mm=39,max_stator_mm=[11,3],max_battery_g=20,arm_angle_deg=45,ducted=True,props_out=True,battery_pos_mm=[-2,0,-6],cda_m2=[0.0026,0.0028,0.0036],source='https://betafpv.com/products/meteor75-pro-brushless-whoop-frame (80.8 mm, 7.73 g) ; '+M75,estimate=['arm_*','body_mm','max_*','battery_pos_mm','cda_m2','props_out']))
# Pavo20 Pro II, 4S with the DJI O4 Pro. Drawings, weights and load curve of the maker; sizes of ring, plate and battery from there.
PAVO='https://betafpv.com/products/pavo20-pro-ii-brushless-whoop-quadcopter'
PAVOL='https://oscarliang.com/betafpv-pavo20-pro-ii-4s/'
L1104='https://betafpv.com/products/lava-series-1104-brushless-motors (load curve with this propeller at 16 V)'
SAG='https://oscarliang.com/whoop-toothpick-lipo-battery/ (measured at 10 A)'
motors+=[
 M('lava1104_5500','BETAFPV LAVA 1104 5500KV',5500,[11,4],5.3,None,420,0.6,7.72,[3,4],1.5,L1104,['r_eff_mohm (fitted to the hover throttle of the review)','idle_a','ripple_a (fitted to the load curve)']),
]
motors[-1]['ripple_a']=1.6
motors.append(M('lava1104_7200','BETAFPV LAVA 1104 7200KV',7200,[11,4],5.3,None,260,0.7,10.2,[2,3],1.5,L1104,['r_eff_mohm, idle_a (from 225 g at 10.2 A and 12 V)','ripple_a (as the 5500KV)']))
motors[-1]['ripple_a']=1.6
props+=[
 P('gfd22x3','Gemfan D2.2 tri-blade',55.88,1.5,3,0.95,0.1369,0.0851,1.5,'https://betafpv.com/products/gemfan-d2-2-3-blade-propellers-1-5mm-shaft ; thrust and current: '+L1104,['ct0, cp0 (from thrust and current at 16 V, with the fitted motor speed)']),
 P('gf2218x3','Gemfan 2218 tri-blade',55.88,1.8,3,0.95,0.1334,0.0818,1.5,'thrust and current: '+L1104,['mass_g (as the D2.2)','ct0, cp0 (from 225 g and 7.53 A at 16 V)']),
]
escs.append(dict(id='cube_g4_30a',name='BETAFPV Cube G4 2-4S 30A AIO',amp_per_motor=30,cells=[2,4],mass_g=8,dims_mm=[33,33,7],source=PAVO,estimate=['mass_g','dims_mm']))
frames.append(dict(id='pavo20pro2',name='BETAFPV Pavo20 Pro II frame',wheelbase_mm=93.9,mass_g=35.7,arm_thickness_mm=2,arm_width_mm=4,body_mm=[56,40,22],max_prop_mm=56.5,min_prop_mm=50,max_stator_mm=[12,5],max_battery_g=75,arm_angle_deg=45,ducted=True,props_out=False,pusher=True,duct_mass_g=14,installed=0.92,camera_mm=[56,0,9.7],battery_pos_mm=[-7,0,-26.8],cda_m2=[0.0036,0.0045,0.0066],source='https://betafpv.com/products/pavo20-pro-ii-brushless-whoop-frame (drawing; 35.7 g with the O4 Pro bracket, 17.8 g of it the duct part)',estimate=['arm_width_mm','body_mm','max_*','battery_pos_mm','cda_m2 (fitted to about 100 km/h in the review)','duct_mass_g (the rings without the posts)','installed (propellers below the plate blow freely: as an open quad)']))
# The 680 above was there before this measurement and stays as the Seeker3 was tuned with it.
batteries.append(B('lava2_680_4s_slim','BETAFPV LAVA II 680 4S 95C slim',4,696,95,64.2,4.2,4.35,[81,26.5,15.5],'https://betafpv.com/collections/batteries/products/lava-ii-4s-battery ; capacity and resistance: '+SAG.replace('10 A','20 A')))
batteries[-1]['estimate']=[]
for b in batteries:
    if b['id']=='lava2_580_4s': b.update(mah=601,dims_mm=[71,26.5,15.5],ir_mohm_cell=6.5,v_max_cell=4.35,source=b['source']+' ; capacity and resistance: '+SAG,estimate=[])
for b in batteries:
    if b['id'] in('lava2_580_1s','lava2_680_1s'): b['estimate'].append('dims_mm[0]')
    if b['id']=='lava2_680_4s': b['estimate'].append('dims_mm')
escs=[e for e in escs if e['id']!='generic_3in_35a']
frames=[f for f in frames if f['id']!='generic3']
batteries=[b for b in batteries if b['id']!='lipo_650_4s']
for f in frames:
    if f['id']=='seeker3': f['max_stator_mm']=[16,7]
    f['max_esc_mm']={'seeker3':36,'air75ii':30,'meteor75pro':30,'pavo20pro2':36}.get(f['id'],50)
json.dump(dict(motors=motors,props=props,batteries=batteries,escs=escs,frames=frames),open(root+'/components.json','w'),indent=1)
X=lambda n,m,p,d:dict(name=n,mass_g=m,pos_mm=p,dims_mm=d)
quads=[
 dict(id='freestyle5',name='GEPRC Vapor X5',frame='vapor_x5',motor='speedx2_2207e_1960',prop='gf5136',battery='cnhl_1300_6s',esc='taker_h60_60a',camera_tilt_deg=25,extras=[{'name': 'camera', 'mass_g': 9, 'pos_mm': [80, 0, 9], 'dims_mm': [20, 19, 19]}, {'name': 'vtx', 'mass_g': 28, 'pos_mm': [-55, 0, 11], 'dims_mm': [34, 25, 12]}, {'name': 'wires_capacitor_receiver', 'mass_g': 4, 'pos_mm': [-10, 0, 12], 'dims_mm': [60, 30, 12]}],cli=[],estimate=['extras (they bring the dry weight to the published 419.5 g)', 'camera_tilt_deg'],source='Dry weight 419.5 g with video unit, 230 mm: https://geprc.com/product/geprc-vapor-x5-hd-o3-freestyle-fpv-drone/'),
 dict(id='air75',name='BETAFPV Air75 II Freestyle',frame='air75ii',motor='bf0802_22000',prop='gf1614',battery='lava2_480_1s',esc='matrix_1s_ii',camera_tilt_deg=25,extras=[{'name': 'canopy_camera_wires', 'mass_g': 4.72, 'pos_mm': [6, 0, 14], 'dims_mm': [26, 22, 16]}],cli=['set yaw_motors_reversed = ON'],source='Dry weight 21.3 g, 0802 22000KV, GF1614, 75 mm: https://betafpv.com/products/air75-ii-brushless-whoop-quadcopter',estimate=['canopy_camera_wires mass is the remainder that brings dry weight to the published 21.3 g']),
 dict(id='meteor75',name='BETAFPV Meteor75 Pro',frame='meteor75pro',motor='bf1102_22000',prop='gf45x3',battery='lava_550_1s',esc='matrix_1s_ii',camera_tilt_deg=25,extras=[{'name': 'canopy_camera_vtx_wires', 'mass_g': 6.39, 'pos_mm': [4, 0, 15], 'dims_mm': [34, 22, 17]}],cli=['set yaw_motors_reversed = ON'],source='31.1 g without and 45.3 g with the 550 mAh pack, 1102 22000KV, Gemfan 45 mm tri-blade, camera 20 to 30 degrees: '+M75,estimate=['esc (reviewed with the F4 5A board, sold later with this one)','canopy_camera_vtx_wires mass is the remainder that brings dry weight to the measured 31.1 g']),
 dict(id='pavo20',name='BETAFPV Pavo20 Pro II',frame='pavo20pro2',motor='lava1104_5500',prop='gfd22x3',battery='lava2_580_4s',esc='cube_g4_30a',camera_tilt_deg=20,electronics_a=0.55,extras=[X('o4_pro_camera',13,[45,0,11],[24,26,26]),X('o4_pro_unit',19,[2,0,14],[38,34,13]),X('wires_plug_screws_strap',12.6,[-16,0,-5],[60,40,14])],
  # the maker's own tune for the O4 Pro on 4S. 4.5 has d_min where 2025.12 has d_max: both the same means a steady D.
  cli=['set yaw_motors_reversed = OFF','set gyro_lpf1_static_hz = 0','set gyro_lpf1_dyn_min_hz = 0','set gyro_lpf2_static_hz = 600','set dyn_notch_count = 1','set dyn_notch_q = 500','set dyn_notch_min_hz = 150','set dterm_lpf1_dyn_min_hz = 86','set dterm_lpf1_dyn_max_hz = 172','set dterm_lpf1_static_hz = 86','set dterm_lpf2_static_hz = 172','set feedforward_averaging = 2_POINT','set feedforward_smooth_factor = 65'],
  # Both as shown in Betaflight by a video review of the 4S; the first is how the drone came, within 6 % of the file of the
  # maker for the G473 board. The filters of the second were not shown: the ones above.
  tunes=[dict(name='factory',cli=['set p_roll = 47','set i_roll = 84','set d_roll = 36','set f_roll = 75','set d_min_roll = 36','set p_pitch = 51','set i_pitch = 92','set d_pitch = 43','set f_pitch = 82','set d_min_pitch = 43','set p_yaw = 47','set i_yaw = 84','set d_yaw = 0','set f_yaw = 75','set d_min_yaw = 0','set iterm_relax_cutoff = 5','set tpa_rate = 70','set tpa_breakpoint = 1340']),
   dict(name='video review',cli=['set p_roll = 71','set i_roll = 115','set d_roll = 82','set f_roll = 153','set d_min_roll = 67','set p_pitch = 75','set i_pitch = 120','set d_pitch = 104','set f_pitch = 159','set d_min_pitch = 83','set p_yaw = 71','set i_yaw = 115','set d_yaw = 0','set f_yaw = 153','set d_min_yaw = 0','set iterm_relax_cutoff = 15','set tpa_rate = 65','set tpa_breakpoint = 1350','set thrust_linear = 20'])],
  source='113.3 g with the O4 Pro, 168.3 g with the 580 mAh pack, hover at about 28 %, about 100 km/h: '+PAVOL+' ; tune: https://support.betafpv.com/hc/en-us/articles/59491910094361 ; parts: '+PAVO,estimate=['electronics_a','camera_tilt_deg (the bracket allows 0 to 40)','how the 32 g of the O4 Pro split','wires_plug_screws_strap mass is the remainder that brings the dry weight to the measured 113.3 g']),
 dict(id='light3',name='DeepSpace Seeker3',frame='seeker3',motor='aether_1505_4000',prop='hqt3x3x3',battery='lava2_680_4s',esc='hakrc_f722_40a',camera_tilt_deg=25,extras=[{'name': 'camera', 'mass_g': 9, 'pos_mm': [54, 0, 10], 'dims_mm': [20, 20, 20]}, {'name': 'vtx', 'mass_g': 24, 'pos_mm': [-34, 0, 11], 'dims_mm': [34, 25, 12]}, {'name': 'gps_mounts_wires', 'mass_g': 21.2, 'pos_mm': [10, 0, 16], 'dims_mm': [90, 26, 20]}],cli=[],estimate=['frame mass and extras (they bring the dry weight to the measured 178 g)', 'camera_tilt_deg'],source='Dry weight 178 g with video unit, 139 mm: https://oscarliang.com/deepspace-seeker3/'),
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
  prop('frame_barn',-28,14,25,clear=9),prop('gap_wall',40,-22,70,clear=7),prop('lookout',-34,-22,15,clear=5),prop('ruin_house',36,18,-20,clear=8),prop('aqueduct',-10,84,95,length=8,clear=14),prop('abbey',96,-52,35,clear=17),prop('concrete_frame',-104,40,80,clear=17,length=5,width=3),prop('boat',-80,-92,40,z=-1.2,clear=1),prop('dock',-62,-98,180,z=-0.6,length=12,clear=4),prop('house',-46,-104,60,variant=4,clear=8),prop('crag',-20,58,clear=5),prop('crag',84,34,clear=5,scale=1.3),prop('crag',40,-70,clear=5,scale=1.2),
  # chapel, then the valley station of the cable car on the same line
  prop('village_church',38,64,24,variant=1,seed=9001,clear=14),prop('cable_car',58,72,45,length=102,variant=2,seed=9002,clear=11),*[prop('air',*xy,clear=c) for *xy,c in((82,96,5),(106,120,5),(130.1,144.1,11),(-88,68.7,5),(-51,71.3,5))],
  prop('covered_bridge',-69.5,70,4,length=27,z=3.4,seed=9003,clear=13),prop('sawmill',-93,-6,90,seed=9004,clear=17)],
 scatter=[dict(types=['ruin_house','frame_barn','gap_wall','lookout','pavilion','henge'],count=17,gap=17,path_gap=9,footprint=5,radius=112),dict(types=['pine'],count=330,gap=3.2,path_gap=4,cluster=.45,radius=200,min_up=.7,max_z=60,scale=1.15),dict(types=['birch','oak'],count=70,gap=6,path_gap=4,radius=115),dict(types=['rock'],count=90,gap=3,path_gap=2,radius=170,min_up=.6),dict(types=['stump'],count=16,path_gap=2,radius=100)]+green())

# Castle Ruins: autumn, a walled hill, a village and a river
cx,cy=22,12
wall=lambda x,y,a,L,**k: prop('castle_wall',x,y,a,length=L,height=5,clear=4,**k)
park=dict(id='park',name='Castle Ruins',size=190,spawn=[-62,8],spawn_yaw_deg=2,water_z=-1.5,
 theme=dict(sky_top=[96,128,176],sky_low=[244,206,164],fog=[232,208,184],water=[92,126,134],peak=[142,122,132],sun=[-.72,.42,.42],fog_dist=560,peaks=.75),
 terrain=dict(seed=23,cell=4,extent=320,amplitude=3.5,scale=52,base=3,edge_height=34,palette=dict(grass=[142,146,70],grass2=[176,156,78],rock=[140,126,112],dirt=[164,132,98],sand=[196,176,134]),features=
  [flat(4,-142,50,5,16),flat(cx,cy,37,11,17),flat(-62,8,8,3),flat(-52,-52,24,4,16),flat(34,-72,14,2),flat(-10,72,12,6),dict(type='hill',x=-88,y=-88,r=40,h=12),dict(type='hill',x=-70,y=80,r=50,h=16),dict(type='hill',x=100,y=95,r=45,h=20)]),
 lines=[dict(type='path',points=[[-62,8],[-40,9],[-20,12],[-2,12],[22,12],[22,-14],[28,-40],[6,-60],[-24,-54],[-52,-50],[-80,-44]],width=3.6),dict(type='path',points=[[-24,-54],[-34,-72],[-44,-96],[-46,-130],[-40,-142]],width=3.6),dict(type='river',points=[[95,320],[88,140],[86,60],[92,0],[86,-50],[108,-130],[100,-320]],width=11,depth=-3.6)],
 gates=[prop('castle_gate',cx-24,cy,0,width=5,height=4.8,clear=9),prop('ruin_arch',cx,cy-24,-90,width=4.8,height=4.2,clear=9),prop('tunnel',34,-72,0,width=5,height=4,length=16,clear=13),prop('bridge',91,0,90,width=7,height=5,z=-1.5,clear=10),prop('rock_arch',-10,72,190,width=5.5,height=4.6,variant=1,clear=9)],
 props=[wall(cx-24,cy+13.2,0,14),wall(cx-24,cy-13.2,0,14),wall(cx,cy+24,90,42),wall(cx-14.8,cy-24,90,13),wall(cx+14.8,cy-24,90,13),wall(cx+24,cy+14,0,14),wall(cx+24,cy-17,0,8),
  prop('tower',cx-24,cy+24,height=10,clear=6),prop('tower',cx-24,cy-24,height=10,clear=6),prop('tower',cx+24,cy+24,height=14,clear=6),prop('tower',cx+24,cy-24,height=7,variant=1,clear=6),prop('tower',cx+9,cy+12,height=17,scale=1.25,clear=7),
  prop('ruin_arch',cx-9,cy+13,0,width=4,height=4,clear=7),prop('ruin_arch',cx+16,cy-6,90,width=4,height=5.5,clear=7),prop('well',cx-8,cy-9,clear=3),prop('crag',cx+27,cy+1,scale=.6,clear=3),
  *[prop('house',x,y,a,variant=v,clear=8) for x,y,a,v in((-40,-42,175,1),(-55,-39,185,2),(-68,-37,200,3),(-38,-64,10,4),(-54,-63,-5,1),(-70,-58,-15,2))],prop('well',-62,-49,clear=3),prop('windmill',-88,-88,40,clear=8),prop('water_tower',-26,-70,clear=5),
  *[prop('fence',x,y,a,length=14,clear=3) for x,y,a in((-20,-42,80),(-46,-76,5),(-62,-74,-8),(-30,24,30),(-44,-6,100))],*[prop('hay',-20+3*(i%3),-30+2.8*(i//3),33*i,clear=2) for i in range(6)],prop('great_ruin',4,-142,6,clear=52,seed=6),prop('abbey',58,86,60,clear=17),prop('aqueduct',-18,46,100,length=9,clear=12),prop('ruin_house',-98,-34,30,clear=8),prop('ruin_house',-96,-8,-15,clear=8),prop('pavilion',cx-9,cy-14,clear=4,scale=.7),prop('gap_wall',cx+18,cy-16,20,clear=5),prop('flag',-58,14,clear=1),prop('flag',-58,2,variant=1,clear=1),
  *[prop('crag',x,y,0,scale=s,variant=1,clear=5) for x,y,s in((70,60,1.3),(64,-34,1.2),(-30,96,1.5),(-92,-130,1.6),(70,-190,1.8))],
  # village church inside its graveyard, the green, a mill and a stone circle by the river
  prop('village_church',-57,-21,0,seed=9001,clear=17),prop('graveyard',-59,-21,0,length=30,width=20,seed=9002,clear=16),prop('lychgate',-44,-21,0,seed=9003,clear=4),prop('air',-37,-21,clear=5),
  prop('market_cross',-29,-38,seed=9004,clear=4),*[prop('bench',-29+4*math.cos(a),-38+4*math.sin(a),round(math.degrees(a)+180),seed=9005,clear=1) for a in(.6,2.2,3.8,5.4)],*[prop('lamp',x,y,clear=1,seed=9006) for x,y in((-34,-44),(-46.5,-30))],
  prop('watermill',100.5,45,90,seed=9007,clear=11),prop('henge',120,-32,seed=9008,clear=11)],
 scatter=[dict(types=['ruin_house','gap_wall','ruin_house','lookout','frame_barn','henge'],count=26,gap=19,path_gap=8,footprint=5,radius=175),dict(types=['autumn','autumn','birch_gold'],count=380,gap=4.5,path_gap=4,cluster=.42,radius=240,min_up=.75),dict(types=['pine'],count=70,gap=4,path_gap=6,cluster=.4,radius=200),dict(types=['rock'],count=90,gap=3,radius=170,min_up=.6),dict(types=['stump'],count=18,radius=110),dict(types=['bush_autumn'],count=130,gap=2),dict(types=['grass_dry','grass_dry','grass','pebble'],count=2600,small=True,path_gap=.1)])

# Lighthouse Island: long lines, beaches, a mountain and a fishing village. Its checkpoints are open air.
air=[(-20,-15),(28,58),(95,92),(150,30),(172,-60),(150,-118),(62,-108),(-30,-88),(-105,-70),(-128,-10),(-80,30)]
airyaw=loop(air)
opn=dict(id='open',name='Lighthouse Island',size=420,spawn=[-20,-40],spawn_yaw_deg=60,water_z=0,
 theme=dict(sky_top=[40,120,200],sky_low=[178,222,240],fog=[186,220,236],water=[36,142,172],peak=[120,150,176],sun=[.5,-.4,.68],fog_dist=1000,peaks=0),
 terrain=dict(seed=5,cell=8,extent=640,amplitude=7,scale=120,base=9,edge_height=-60,sand_above=3,snow_z=95,features=
  [dict(type='hill',x=130,y=150,r=190,h=78),dict(type='hill',x=60,y=210,r=110,h=34),dict(type='hill',x=-170,y=140,r=130,h=30),dict(type='hill',x=60,y=-270,r=170,h=-34),dict(type='hill',x=-330,y=40,r=150,h=-26),dict(type='hill',x=330,y=-120,r=140,h=-28),
   flat(-20,-40,14,10,26),flat(-60,-130,42,6,40),flat(-250,-210,22,17,34),flat(170,-150,24,9,26),flat(110,10,17,27,20)]),
 lines=[dict(type='path',points=[[-250,-205],[-190,-180],[-120,-150],[-60,-125],[-20,-40],[30,30],[60,90],[110,110]],width=9)],gates=[dict(type='air',at=list(air[i]),yaw_deg=airyaw[i],width=9,height=7,sill=2.5,clear=9) for i in range(len(air))],
 props=[prop('bando',-150,-60,30,scale=1.2,clear=22),prop('bando',240,30,-20,scale=1.2,clear=22),prop('abbey',-10,130,70,scale=1.2,clear=22),prop('shipwreck',-8,-214,25,z=-.4,clear=12),prop('aqueduct',60,-70,-40,length=14,scale=1.2,clear=24),prop('henge',-205,150,clear=11),prop('lighthouse',-250,-212,60,scale=1.5,clear=14),prop('house',-232,-196,30,variant=1,clear=9),*[prop('house',x,y,a,clear=9) for x,y,a in((-84,-112,190),(-68,-106,185),(-46,-104,170),(-88,-140,20),(-70,-146,5),(-52,-148,-5),(-32,-138,-20))],prop('windmill',-100,-92,240,clear=9),prop('well',-62,-126,clear=3),prop('water_tower',-34,-112,clear=5),
  prop('dock',-40,-176,-75,z=1.1,length=30,clear=6),prop('boat',-30,-200,20,z=0,clear=2),prop('boat',-18,-190,70,z=0,clear=2),prop('boat',-52,-206,120,z=0,scale=1.3,clear=2),prop('boat',40,-260,200,z=0,scale=1.6,clear=2),
  prop('rock_arch',60,-300,20,width=9,height=8,z=-3,scale=2.2,variant=1,clear=20),prop('rock_arch',370,-150,100,width=8,height=7,z=-3,scale=2.4,variant=1,clear=20),prop('rock_arch',30,60,45,width=9,height=8,scale=1.4,clear=16),
  *[prop('crag',x,y,0,z=-3,scale=s,variant=1,clear=8) for x,y,s in((90,-320,4),(20,-340,3),(130,-290,2.6),(400,-90,4.5),(350,-210,3.2),(-360,20,4),(-390,80,3))],
  *[prop('crag',x,y,0,scale=s,clear=8) for x,y,s in((90,70,2.4),(160,60,2.8),(210,130,3),(-140,90,2.4),(40,150,2.6),(-190,190,2.6))],prop('tower',130,150,height=13,variant=1,scale=1.4,clear=10),prop('castle_wall',142,150,90,length=16,clear=6),
  prop('barn',170,-150,20,width=6,height=4.6,length=16,clear=14),prop('silo',186,-138,clear=4),prop('silo',191,-136,clear=4),*[prop('hay',150+5*(i%4),-172+4*(i//4),50*i,clear=2) for i in range(11)],*[prop('fence',170+a,-184+b,c,length=26,clear=3) for a,b,c in((0,0,0),(28,0,0),(43,16,90),(43,44,90))],
  *[prop('bridge',-120+0*i,20,90,width=8,height=7,clear=12) for i in range(1)],
  # harbour, wind farm, temple and the mast on the summit
  prop('quay',30,-168,34,length=52,width=13,z=1.8,seed=9001,clear=14),*[prop('harbour_crane',30+k*math.cos(math.radians(34)),-168+k*math.sin(math.radians(34)),34,z=1.8,variant=v,seed=9002+v,clear=10) for k,v in((-14,0),(14,1))],prop('boathouse',91.5,-148.5,-56,z=0,length=15,seed=9004,clear=10),
  *[prop('boat',x,y,a,z=0,scale=s,seed=9010+i,clear=3) for i,(x,y,a,s) in enumerate(((41,-172,34,1.5),(24,-183,34,1.3),(102,-164,-50,1)))],
  *[prop('wind_turbine',x,y,205,seed=9020+i,clear=8) for i,(x,y) in enumerate(((-175,70),(-195,115),(-160,155)))],prop('temple',110,10,25,seed=9030,clear=20),prop('radio_mast',98,187,30,seed=9031,clear=20)],
 scatter=[dict(types=['ruin_house','gap_wall','lookout','frame_barn','pavilion','henge','ruin_house','abbey','bando'],count=80,gap=30,path_gap=12,footprint=8,radius=330),dict(types=['palm'],count=150,gap=6,max_z=5.5,radius=430,min_up=.85,scale=1.15),dict(types=['oak','oak','birch'],count=230,gap=7,cluster=.5,radius=360,path_gap=4,max_z=34,scale=1.25),dict(types=['pine'],count=330,gap=5,cluster=.5,radius=330,path_gap=4,min_up=.72,scale=1.5),dict(types=['rock'],count=160,gap=4,radius=430,min_up=.5,scale=1.6),dict(types=['bush'],count=200,gap=3,radius=350,scale=1.4),dict(types=['grass','grass','flower'],count=3000,radius=200,small=True)])
import random
# Construction Site: dense, for whoops, 3-inch and aggressive 5-inch flying
rng=random.Random(4); U=rng.uniform
pts=[(-2,-21),(20,-25),(46,-24),(56,6),(46,46),(10,36),(-17,31),(-55,22),(-50,-10),(-27,-23)]  # round every building, through none
yaw=loop(pts)
kind=[dict(type='scaffold_gate',width=4.2,height=3.2),dict(type='pipe_gate',width=3.4,height=3.4,length=5),dict(type='formwork',width=3.2,height=2.8),dict(type='scaffold_gate',width=3.4,height=2.8),dict(type='pipe_gate',width=3.2,height=3.2,length=7),
 dict(type='formwork',width=3,height=2.8),dict(type='scaffold_gate',width=3.6,height=3),dict(type='pipe_gate',width=3.4,height=3.4,length=4),dict(type='formwork',width=3.4,height=3),dict(type='pipe_gate',width=3.6,height=3.6,length=6)]
yard=[]
for i in range(5):
    for j in range(4):
        x=-52+i*8.2+U(-.5,.5); y=-57+j*6.6+U(-.4,.4)
        if rng.random()<.12: continue
        yard.append(prop('container_stack' if rng.random()<.32 else 'container',x,y,rng.choice([0,0,90])+U(-4,4),variant=int(rng.random()<.35),clear=4))
site=dict(id='site',name='Construction Site',size=84,spawn=[-11.84,-17.08],spawn_yaw_deg=-21.7,water_z=-6,
 theme=dict(sky_top=[104,146,190],sky_low=[214,218,214],fog=[208,210,206],water=[110,120,96],peak=[136,144,154],sun=[-.5,-.5,.6],fog_dist=460,peaks=.5),
 terrain=dict(seed=41,cell=2,extent=150,amplitude=.7,scale=26,base=2,edge_height=16,palette=dict(grass=[158,134,100],grass2=[136,124,88],rock=[128,116,100],dirt=[178,158,126],sand=[170,140,100]),features=[flat(-2,8,24,2,5),flat(-38,38,14,2,5),flat(30,22,17,2,5),flat(42,-4,12,2,5),flat(29,-46,9,-2.4,3.2),flat(-14,-22,4,2,5)]+[flat(x,y,4,2,5) for x,y in pts]),
 lines=[dict(type='path',points=pts,closed=True,width=3.2)],
 gates=[dict(at=list(pts[i]),yaw_deg=yaw[i],clear=5,**kind[i]) for i in range(10)],
 props=[prop('concrete_frame',-2,8,0,length=6,width=4,variant=4,clear=17),prop('concrete_frame',-38,38,8,length=4,width=3,variant=5,clear=12),prop('concrete_frame',42,-4,90,length=3,width=3,variant=3,clear=9),prop('steel_hall',30,22,90,length=26,clear=14),prop('crane',17,27,-120,height=27,clear=4),prop('crane',-20,-6,70,height=22,length=20,clear=4),
  prop('struts',29,-46,0,width=17,z=.4,clear=1),prop('pipe_stack',26,-46,20,clear=3),prop('excavator',34,-42,140,clear=4),prop('spoil',14,-44,30,clear=5),prop('spoil',44,-46,100,clear=5,scale=1.2),*yard,
  *[prop('scaffold',x,y,a,length=l,variant=v,clear=3) for x,y,a,l,v in((-2,19.4,0,20,4),(-18,8,90,14,3),(-38,47.8,8,14,4),(50.5,-3,90,10,3),(-2,-3.6,0,12,2),(22,8,0,10,2),(-25,15,40,10,3),(0,50,0,18,3),(-58,2,90,14,2),(60,30,90,16,3))],
  prop('site_cabin',-30,8,90,variant=3,clear=4),prop('site_cabin',-34,8,90,variant=2,clear=4),prop('truck',-34,-24,20,clear=4),prop('truck',58,-36,100,clear=4),prop('excavator',-62,40,30,clear=4),prop('truck',30,54,10,clear=4),
  prop('formwork',-30,20,20,width=2.2,height=2.2,clear=4),prop('formwork',28,44,30,width=2.2,height=2.4,clear=4),prop('silo',58,-52,clear=3),prop('silo',62,-51,clear=3),
  *[prop('hoarding',x,y,a,length=32,clear=0) for a,L in((0,[(-50,-68),(-17,-68),(17,-68),(50,-68),(-50,68),(-17,68),(50,68)]),(90,[(-68,-50),(-68,-17),(-68,17),(-68,50),(68,-50),(68,-17),(68,17),(68,50)])) for x,y in L],
  # gantry crane over the container yard, concrete plant with its conveyor, viaduct under construction
  prop('gantry_crane',-37,-47.5,width=28,height=13,seed=9001,clear=3),*[prop('air',-37,y,clear=5) for y in(-61.5,-33.5)],prop('concrete_plant',52.5,-60,180,length=13,seed=9002,clear=8),*[prop('air',x,-60,clear=7) for x in(43,36)],prop('bridge_pier',-61,-27,90,length=20,seed=9003,clear=7),*[prop('air',-61,y,clear=6) for y in(-37,-17)]],
 scatter=[dict(types=['pipe_stack','rebar_cage','beam_stack','scaffold','rebar_cage','formwork','container'],count=34,gap=6,path_gap=3.2,radius=62,min_up=.93),dict(types=['pallet','pallet','barrier','beam_stack','crates','light_mast','rebar_cage','hay'][:7],count=170,gap=3,path_gap=1.2,radius=64),dict(types=['pebble'],count=700,small=True,radius=70),dict(types=['grass_dry'],count=500,small=True),dict(types=['pine','oak','birch'],count=150,gap=4,radius=140,x=0,y=0,min_up=.6,max_z=40)])
site['scatter'][-1].update(min_radius=74)  # trees only outside the fence

# Old Town: narrow streets, passages, arches and ruined houses
rng=random.Random(9); U=rng.uniform
def cuts(n,lo,hi):
    x=0; o=[]
    for i in range(n):
        w=U(lo,hi); st=U(5.2,6.8); o.append((x,x+w,st)); x+=w+st
    m=(x-o[-1][2])/2; return [(a-m,b-m,c) for a,b,c in o]
cols=cuts(7,17,24); rows=cuts(6,16,22)
V=[(c[1]+c[2]/2,c[2]) for c in cols[:-1]]; H=[(r[1]+r[2]/2,r[2]) for r in rows[:-1]]
mx=lambda i:(cols[i][0]+cols[i][1])/2
my=lambda j:(rows[j][0]+rows[j][1])/2
X0,X1,Y0,Y1=cols[0][0],cols[-1][1],rows[0][0],rows[-1][1]
special={(3,3):'plaza',(1,1):'market',(5,4):'abbey',(5,1):'ruins',(2,4):'hall',(3,4):'square',(4,4):'church',(0,3):'garden'}
tp=[]
for i,c in enumerate(cols):
    for j,r in enumerate(rows):
        x,y=mx(i),my(j); k=special.get((i,j)); n0=len(tp)
        if k=='plaza': tp+=[prop('clock_tower',x+4,y+3,20,clear=4),prop('fountain',x-5,y-2,clear=4)]+[prop('stall',x+U(-9,9),y+q*7.5,U(-12,12),clear=2) for q in(-1,1) for _ in range(3)]
        elif k=='market': tp+=[prop('market_hall',x,y,0,length=round(c[1]-c[0]-3,1),clear=9)]+[prop('stall',x-6+4*q,y-5.8+11.6*(q%2),0,clear=1) for q in range(4)]
        elif k=='abbey': tp+=[prop('abbey',x,rows[4][0]+6,0,scale=.85,clear=12)]
        elif k=='ruins': tp+=[prop('townhouse',x-5,y-4,90,length=8,width=9,height=7,variant=2,clear=5),prop('townhouse',x+5,y-4,90,length=8,width=8,height=4.2,variant=2,clear=5),prop('ruin_house',x-3,y+5,0,clear=5),prop('gap_wall',x+7,y+4,0,scale=.8,clear=3)]
        elif k=='hall': tp+=[dict(prop('air',x,y),gone=1) for _ in range(4)]
        elif k=='garden': [U(0,1) for _ in range(3)]  # the house of a track stands here
        else:
            for side in(-1,1):
                d=min(8,(r[1]-r[0])/2-1.4); u=c[0]
                while u<c[1]-4:
                    w=min(U(5.6,8.6),c[1]-u)
                    if c[1]-u-w<4.5: w=c[1]-u
                    t=rng.random(); v=1 if t<.24 else 2 if t<.4 else 0
                    yy=(r[0]+d/2) if side<0 else (r[1]-d/2)
                    if t<.93: tp.append(prop('townhouse',u+w/2,yy,90*side,length=round(d,2),width=round(w,2),height=round(U(5.2,9.5),2),variant=v,clear=min(d,w)*.6))
                    else: tp.append(prop('crates',u+w/2,yy,U(0,360),clear=2))
                    u+=w+(1.7 if rng.random()<.3 else .02)
            tp+=[prop(rng.choice(['crates','well','crates','stall','birch']),x+U(-6,6),y,U(0,360),clear=2,scale=.8)]
        if k in('square','church'): [p.update(gone=1) for p in tp[n0:]]  # the houses before the square was there
def street(v,i,at,rev): # gate across vertical street i at y=at, or horizontal
    c,w=(V if v else H)[i]; return dict(at=[round(c,2),round(at,2)] if v else [round(at,2),round(c,2)],yaw_deg=(-90 if rev else 90) if v else (180 if rev else 0),width=round(w-1.3,2),type='street_arch',clear=5)
tg=[street(0,0,mx(2),0),street(0,0,mx(4),0),street(1,5,my(1),0),street(1,5,my(3),0),street(0,3,mx(4),1),street(1,3,my(4)+1,0),street(0,4,mx(2),1),street(1,0,my(4),1),street(1,0,my(2),1)]
for g,h in zip(tg,(3.4,3.1,3.6,3.1,3.4,3,3.4,3.1,3.6)): g['height']=h
used={(round(g['at'][0]),round(g['at'][1])) for g in tg}
for i in range(6):
    for j in range(6):
        p=(V[i][0],my(j))
        if (round(p[0]),round(p[1])) in used or rng.random()<.35: continue
        tp.append(prop('laundry',p[0],p[1]+U(-4,4),90+90,width=round(V[i][1]+.6,1),lift=round(U(3.6,5.4),1),clear=0) if rng.random()<.65 else prop('street_arch',p[0],p[1],90,width=round(V[i][1]-1.3,2),height=3.2,clear=3))
for i in range(7):
    for j in range(5):
        p=(mx(i),H[j][0])
        if (round(p[0]),round(p[1])) in used or rng.random()<.35: continue
        tp.append(prop('laundry',p[0]+U(-4,4),p[1],0,width=round(H[j][1]+.6,1),lift=round(U(3.6,5.4),1),clear=0) if rng.random()<.7 else prop('street_arch',p[0],p[1],0,width=round(H[j][1]-1.3,2),height=3.2,clear=3))
for n,p in enumerate(tp):  # a house keeps its look when something else goes; no lines and arches across the open square
    p['seed']=1001+n; x,y=p['at']
    if p['type'] in('laundry','street_arch') and rows[3][0]-2<y<rows[5][0]-1 and (X0+45<x<cols[4][0] or y>rows[4][0] and abs(x-V[4][0])<1): p['gone']=1
tp=[p for p in tp if not p.pop('gone',0)]
# The great square: two blocks and the street between them. Town hall, square and church stand on one axis.
QX,QY=mx(3),rows[4][0]+6; Q0,Q1=cols[3][0],cols[3][1]; QT=rows[4][1]
tp+=[prop('church',26,QY,0,seed=9001,clear=13),prop('town_hall',mx(2)+4.5,QY,0,seed=9002,clear=9),prop('arcade',QX-1,QT-2.4,0,length=22,seed=9003,clear=8),prop('statue',QX,QY+5.2,0,seed=9004,clear=5)]
tp+=[prop('cafe',x,y,a,variant=v,seed=9010+v,clear=4) for x,y,a,v in((Q0+3.6,rows[4][0]-2.5,10,1),(Q1-3.5,rows[4][0]-3,-15,4),(Q0+3.4,QY+4.6,20,3))]
tp+=[prop('lamp',x,y,seed=9020,clear=1) for x,y in((Q0+.6,rows[3][0]+1),(Q1-.6,rows[3][0]+1),(Q0+.6,QY-3.4),(Q1-.6,QY-3.4),(Q0+.6,QY+3.4),(Q1-3.4,QY+3.4))]
tp+=[prop('bench',QX+4*math.cos(a),QY+5.2+4*math.sin(a),round(math.degrees(a)),seed=9021,clear=1) for a in(-2.4,-.75)]+[prop(t,x,y,40*n,seed=9030+n,scale=.8,clear=2) for n,(t,x,y) in enumerate((('oak',Q1-3,QY+6),('birch',mx(2)-3,QT-3),('oak',mx(2)+4,QT-3.5),('oak',31,QT-3),('birch',25.5,QT-2.5),('birch',mx(2)-7,QY-4.5)))]
tp+=[prop('air',x,QT-2.4,clear=5) for x in(Q0-2,Q1+1)]
tp+=[prop('bench',28.4,QT-3.2,-90,seed=9022,clear=1),prop('well',34,QT-6,seed=9023,clear=2,scale=.8)]
wl=lambda x,y,a,L:prop('castle_wall',x,y,a,length=L,height=5.5,clear=5)
e=9
tp+=[wl((X0+X1)/2-s*(X1-X0)/4-s*4,y,90,(X1-X0)/2) for y in(Y0-e,Y1+e) for s in(-1,1)]+[wl(x,(Y0+Y1)/2-s*(Y1-Y0)/4-s*4,0,(Y1-Y0)/2) for x in(X0-e,X1+e) for s in(-1,1)]
tp+=[prop('tower',x,y,height=h,variant=v,clear=5) for x,y,h,v in((X0-e,Y0-e,10,0),(X1+e,Y0-e,8,1),(X0-e,Y1+e,9,0),(X1+e,Y1+e,12,0))]
R=lambda v:round(v,2)
town=dict(id='town',name='Old Town',size=125,spawn=[R(cols[1][0]),R(H[0][0])],spawn_yaw_deg=0,water_z=-9,
 theme=dict(sky_top=[72,122,186],sky_low=[236,214,184],fog=[222,210,194],water=[92,126,134],peak=[128,126,146],sun=[.6,-.42,.52],fog_dist=520,peaks=.8),
 terrain=dict(seed=61,cell=4,extent=240,amplitude=1.1,scale=46,base=3,edge_height=36,palette=dict(grass=[126,144,78],grass2=[150,152,88],dirt=[176,166,150],rock=[138,128,116]),features=[dict(type='hill',x=0,y=30,r=120,h=5)]),
 lines=[dict(type='path',points=[[R(c),R(Y0-14)],[R(c),R(Y1+14)]],width=R(w*.9)) for c,w in V]+[dict(type='path',points=[[R(X0-14),R(c)],[R(X1+14),R(c)]],width=R(w*.9)) for c,w in H]+[dict(type='path',points=[[R(QX),R(rows[3][0])],[R(QX),R(QT)]],width=R(Q1-Q0))],
 gates=tg,props=tp,
 scatter=[dict(types=['crates','stall','crates','barrier'][:3],count=60,gap=3.4,path_gap=-1.3,radius=80),dict(types=['oak','birch','pine'],count=260,gap=5,radius=230,min_radius=104,min_up=.7),dict(types=['ruin_house','gap_wall','lookout','henge','frame_barn'],count=12,gap=20,footprint=5,radius=140,min_radius=104),dict(types=['bush'],count=70,gap=2,radius=130),dict(types=['grass','grass','pebble'],count=1500,small=True,path_gap=.2),dict(types=['flower'],count=200,small=True)])
# ---- tracks ----
# A track is a list of checkpoints in flying order; the first is its start portal. `up` is the height of the centre above
# the ground. tests/test_tracks.cpp flies every one of them, so a layout that cannot be flown does not get through.
class Course:
    def __init__(s,m,id,name): s.m=m; s.t=dict(id=id,name=name,gates=[]); m.setdefault('tracks',[]).append(s.t); s.n=len(m['tracks'])
    def put(s,t,x,y,yaw=0,**k): k.setdefault('clear',5); k.setdefault('seed',7000+100*s.n+len(s.m['props'])); s.m['props'].append(prop(t,x,y,round(yaw,1),**k)); return s
    def air(s,x,y,up,yaw,w=6,h=5,pitch=0,on=None):  # checkpoint without anything around it
        g=dict(at=[round(x,2),round(y,2)],up=up,yaw_deg=round(yaw,1),width=w,height=h)
        if pitch: g['pitch_deg']=pitch
        if on: g['ground_at']=[round(on[0],2),round(on[1],2)]
        s.t['gates'].append(g); return s
    def own(s,i,rev=False): s.t['gates'].append(dict(gate=i,reverse=True) if rev else dict(gate=i)); return s  # opening that the map has anyway
    def gate(s,x,y,yaw,w=3.6,h=3,sill=.7,n=1): s.put('race_gate',x,y,yaw,width=w,height=h,length=sill,variant=n); return s.air(x,y,round(sill+h/2,2),yaw,w,h)
    def loop(s,x,y,yaw,size=7.5,**k):  # power loop: through, up, back over the top, through again
        s.gate(x,y,yaw,**k); g=s.t['gates'][-1]; s.air(x,y,g['up']+size,yaw+180,7,6); s.t['gates'].append(dict(g)); return s
    def splits(s,x,y,yaw,up=9,w=3.6,h=3):  # split-S: through the high opening, half roll, down and back through the low one
        s.put('race_gate',x,y,yaw,width=w,height=h,length=.7,variant=1).put('race_gate',x,y,yaw,width=w,height=h,length=up-h/2,variant=1)
        return s.air(x,y,up,yaw,w,h).air(x,y,.7+h/2,yaw+180,w,h)
    def orbit(s,x,y,r,a,turn=1,up=2.4,rise=0,n=4,mast=True,solid=True,w=3.4,h=3):  # n checkpoints round a post, from angle a on
        if mast: s.put('post',x,y,height=up+rise*n+5)
        seen={}
        for i in range(n):
            q=math.radians(a+turn*90*i); X,Y=x+r*math.cos(q),y+r*math.sin(q); z=up+rise*i; yaw=a+turn*90*i+90*turn
            if solid and i<4: s.put('race_gate',X,Y,yaw,width=w,height=h,length=round(z-h/2,2),variant=1)
            s.air(X,Y,z,yaw,w if solid else 5,h if solid else 5,on=None if solid else (x,y))
        return s
    def dive(s,x,y,h,yaw=0,w=3.8): s.put('dive_gate',x,y,yaw,width=w,height=h); return s.air(x,y,h,yaw,w,w,-90)
    def house(s,x,y,yaw,style,H=9,L=9.5,W=6.5):  # in through the roof, out of the front
        s.put('dive_house',x,y,yaw,length=L,width=W,height=H,variant=style,clear=9); a=math.radians(yaw); c,q=math.cos(a),math.sin(a)
        d=-L/2+3; s.air(x+d*c,y+d*q,H+.2,yaw,3.8,3.8,-90,on=(x,y)); return s.air(x+L/2*c,y+L/2*q,2.6,yaw,4,4.2,on=(x,y))
    def slalom(s,pts,yaw,up=2.6,side=2.4):  # flags, passed left and right in turn
        for i,(x,y) in enumerate(pts):
            s.put('race_flag',x,y,yaw,clear=3); a=math.radians(yaw+90); k=side if i%2 else -side
            s.air(x+k*math.cos(a),y+k*math.sin(a),up,yaw,4.2,4.4)
        return s
def at(x,y,yaw,u,v=0,k=1): a=math.radians(yaw); return x+k*(u*math.cos(a)-v*math.sin(a)),y+k*(u*math.sin(a)+v*math.cos(a))
for m,n in((race,'Valley Round'),(park,'Castle Round'),(opn,'Island Round'),(site,'Site Round'),(town,'Old Town Round')):
    c=Course(m,'round',n)
    for i in range(len(m['gates'])): c.own(i)

# Construction Site
c=Course(site,'crane','Crane Climb')
c.gate(-11,-35,-8).gate(23,-14,75).air(18.5,8,8,80).orbit(17,27,6.3,-30,1,11,2.5,6,mast=False,solid=False).air(-4,20,19,205).dive(-36,-6,9,-60).gate(-33,-19,-50)
c=Course(site,'north','North Yard')
c.gate(38,61,180).slalom([(26,60),(17,60),(8,60),(-1,60)],180).loop(-16,60,180).orbit(-48,57,6.5,90,1,2.4).air(-20,56,9.5,2).air(18,57,10,2).splits(54,61,0)
c=Course(site,'hall','Hall, Roof and Window')
c.gate(33,-12,95).air(32,9,3,90,8,4).air(30,35,3,90,8,4).gate(38,56,20).air(56,40,8,-75).air(44,16,13,-105).air(30,-24,14,-130).house(4,-46,90,2,10).gate(16,-28,20)

# Alpine Valley
q=lambda t:at(-10,84,95,0,t)
c=Course(race,'arches','Aqueduct Weave')
c.gate(27,84,-90).air(*q(-22.4),3.6,95,4.4,6).air(*q(-9.6),3.6,-85,4.4,6).air(*q(9.6),3.6,95,4.4,6).air(*q(9.6),15.5,-85,7,6).air(*q(9.6),3.6,95,4.4,6).gate(2,103,10)
c=Course(race,'farm','Farmyard')
c.gate(-38,-2,-70).orbit(-9,-14,7.6,225,1,2.4,0,5,mast=False).gate(-3.6,-19.4,45).air(34,-30,8,40).air(32,22,15,165).house(4,25,180,3,9).air(*at(-28,14,25,0),1.9,205,5,3.2)
c=Course(race,'abbey','Abbey Loop')
c.gate(108,18,-90).air(*at(96,-52,35,-11),2.6,35,4,4.4).air(*at(96,-52,35,11),2.4,35,3.4,4.2).air(*at(96,-52,35,0),16,215,8,6).gate(66,-46,110).slalom([(74,-14),(74,-3),(74,8),(74,19)],90).splits(80,52,90,8)

# Castle Ruins
c=Course(park,'keep','Castle Yard')
c.gate(6,56,-90).air(5,36,8.5,-90).air(13,25,2.1,0,4,4).orbit(31,24,7.4,270,1,2.4,0,5,mast=False).air(46,9,3,-10,8,5).air(66,34,11,85).air(42,78,17,180).house(20,76,-90,1,11)
c=Course(park,'village','Village')
c.gate(-22,-50,180).air(-54,-51,2.4,178,7,4.4).orbit(-94,-56,6.6,90,1,2.4,0,7).loop(-70,-78,-5).slalom([(-56,-80),(-46,-81),(-36,-82)],-5).air(-14,-70,3,90)
c=Course(park,'ruin','Lost Halls')
c.gate(-14,-94,-90).air(18,-106,13,-10).air(29.1,-117,4.3,0,2.4,2.4,-90,on=(4,-142)).air(52,-127.5,2.6,0,5,4).air(44,-146,14,185).air(13.75,-149,4.3,0,2.4,2.4,-90,on=(4,-142)).air(28,-182,2.6,-90,5,4).air(-56,-150,9,90,8,6)

# Lighthouse Island
c=Course(opn,'bando','Through the Block')
B=(-150,-60,30); c.gate(-112,-40,35).loop(-88,-26,20).air(-84,8,12,140).air(*at(*B,14),20,210).air(*at(*B,-2.5,0,1.2),12,30,4.4,4.4,-90,on=B[:2]).air(*at(*B,10,0,1.2),2.1,30,4.8,3.2,on=B[:2])
c=Course(opn,'light','Lighthouse Spiral')
c.gate(-200,-178,200).orbit(-250,-212,11,90,1,4,4,9,mast=False,solid=False).dive(-276,-200,10,20).loop(-240,-168,30)
q=lambda t:at(60,-70,-40,0,t,1.2)
c=Course(opn,'arches','Aqueduct Loops')
a1,a2=q(-16),q(9.6)
c.gate(72,-112,110).air(*a1,4.6,140,5.4,7).air(*a1,19,-40,8,6).air(*a1,4.6,140,5.4,7).air(18,-40,6,20).air(*q(-3.2),4.6,-40,5.4,7).air(100,-86,7,30).air(*a2,4.6,140,5.4,7).gate(44,-24,190).air(*q(-28.8),16,-50)

# Old Town
c=Course(town,'belfry','Belfry')
x4,y2,y3=V[4][0],H[2][0],H[3][0]; T=(mx(3)+4,my(3)+3)
c.gate(x4,-60,90).air(x4,-24.5,3.4,90,4,4).air(x4-9,y2,3,180,4,4).air(V[2][0],y2+1,8,130).air(*T,16.8,20,3.2,3,on=T).air(24,20,18,-10).air(66,-20,15,-85).air(52,-78,5,-170)
c=Course(town,'attic','Through the Attic')
c.gate(V[1][0]-3,y2,0,w=3.4).air(mx(2),y2,1.7,0,4,3).air(V[2][0]+4,y2+2,5,20,5,4).orbit(*T,8.6,-60,1,7,2.4,5,mast=False,solid=False).air(-20,24,17,180).air(-60,20,16,185).house(mx(0),my(3)+.5,-90,0,8.5,8.5)
c=Course(town,'wall','City Wall')
yi,yo=Y1+4.4,Y1+23
c.gate(-58,yi,0).slalom([(-38,yi),(-27,yi),(-16,yi),(-5,yi)],0,side=2).loop(18,yi,0).air(60,yi,4,0,6,5).air(80,Y1+13,12,95).gate(52,yo,180).orbit(12,yo+6.5,6.5,-90,-1,2.4,0,5).gate(-36,yo,180).air(-80,Y1+13,11,-95)
# ---- tracks through the landmarks ----
c=Course(site,'gantry','Gantry Run')
c.gate(14,-75,0).air(52.5,-60,2.42,90,4.4,4).air(28,-40,14,175,8,6).air(-48,-8,9,190,6,5).air(-61,-27,3.5,-90,3.6,4.4).air(-37,-61.5,4.2,90,6,6).air(-37,-33.5,4.5,90,6,6).air(-19,-36,13,-70,6,5).dive(-10,-70,9,0)
c=Course(race,'cable','Cable Car')
c.gate(16,54,24).air(31.6,61.1,2.2,24,3.2,3.4).air(38,64,2.83,24,3.6,3.8).air(58,72,5.17,45,5.2,4.4).air(82,96,4.6,45,6,6).air(31.6,61.1,12.43,204,3.3,3.6).air(-82.5,69.1,3.93,184,4.4,3.9).air(-82,46,6,0,8,6).air(-50,50,8,15,8,6).air(-14,66,5,-20,8,6)
c=Course(park,'church','Church and Mill')
c.gate(-26,-21,180).air(-44,-21,1.5,180,3.6,3).air(-50.5,-21,2.34,180,3.6,3.8).air(-66,-21,1.83,180,3.2,3.4).air(-65.6,-21,14.19,0,3.3,3.6).air(40,-34,9,-5,8,6).air(120,-32,2.6,20,7,5).air(100.5,45,2.29,90,3.8,3.5).air(60,72,12,190,8,6).air(-16,34,8,-115,8,6)
c=Course(opn,'harbour','Harbour')
c.gate(80,-134,-50).air(91.5,-148.5,3.24,-56,5.6,4.6).air(82,-174,12.4,180,7,5).air(41.6,-160.2,6.25,214,6.4,5.6).air(18.4,-175.8,7.89,214,6.4,5.6).air(12,-140,14,70,8,6).air(110,10,3.6,25,4,5).air(134,-30,8,-100,8,6)
c=Course(town,'cathedral','Cathedral')
c.gate(-14,35,0).loop(1,35,0).air(16.5,35,8.11,0,3.5,3.5).air(35.8,35,3.02,0,4.2,4.7).air(63,45,10,90,6,5).air(46,57,19,185,6,5).air(18.8,43.6,18.5,180,3.5,3.5).air(-3,45.5,2.06,180,3.8,3.9).air(-23.6,35,3.02,0,4.2,4)
# ---- start platforms ----
# x, y and direction of the box each track starts from: close to its start portal, facing it, and at least 3 m away from
# the line of every track of the map, so that it is not in the way at the end of a lap. tests/test_tracks.cpp checks this.
# The round of the building site starts from the platform of the map.
STARTS=dict(
  race=dict(round=(67.81,-9.01,101.4),arches=(29.5,94,-104),farm=(-42.36,7.05,-64.3),abbey=(109.5,27,-99.5),cable=(8.13,48.31,35.9)),
  park=dict(round=(-10,7.5,29.4),keep=(3,64.5,-70.6),village=(-13,-50,180),ruin=(-12.5,-80,-96.1),church=(-16,-24.5,160.7)),
  open=dict(round=(-28.71,-17.25,14.5),bando=(-115.97,-48.27,64.4),light=(-191.11,-179.02,173.4),arches=(71.62,-121.18,87.6),harbour=(71.66,-127.95,-36)),
  site=dict(crane=(-16.39,-26.67,-57.1),north=(45.5,66,-146.3),hall=(35.37,-21.83,103.5),gantry=(6.5,-80,33.7)),
  town=dict(round=(-41.56,-50.73,12.5),belfry=(37.06,-72.5,80.9),attic=(-60.87,2.18,-6.3),wall=(-65,70.71,32.7),cathedral=(-32,34,3.2)),
)
for m in(race,park,opn,site,town):
    for t in m['tracks']:
        if t['id'] in STARTS[m['id']]: t['start']=list(STARTS[m['id']][t['id']])
for m in(race,park,opn,site,town): json.dump(m,open(f"{root}/maps/{m['id']}.json",'w'),separators=(',',':'))
