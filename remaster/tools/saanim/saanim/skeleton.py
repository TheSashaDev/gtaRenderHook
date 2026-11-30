"""GTA SA ped skeleton IDs and mappings.

Bone IDs are verified against gta-reversed's eBoneTag source:
https://gta-reversed.github.io/gta-reversed/eBoneTag_8h_source.html.
Hierarchy is the conventional SA ped hierarchy (root->pelvis->spine->neck->head,
with limbs branching from clavicles/pelvis); exact model bind translations must
be read from the user's DFF, not guessed here.
"""
from dataclasses import dataclass
BONES=[('root',0,-1),('pelvis',1,0),('spine',2,1),('spine1',3,2),('neck',4,3),('head',5,4),
 ('r_clavicle',21,3),('r_upperarm',22,6),('r_forearm',23,7),('r_hand',24,8),('r_finger',25,9),('r_finger01',26,10),
 ('l_clavicle',31,3),('l_upperarm',32,12),('l_forearm',33,13),('l_hand',34,14),('l_finger',35,15),('l_finger01',36,16),
 ('l_thigh',41,1),('l_calf',42,18),('l_foot',43,19),('l_toe0',44,20),('r_thigh',51,1),('r_calf',52,22),('r_foot',53,23),('r_toe0',54,24)]
BONE_IDS={n:i for n,i,_ in BONES}; PARENTS={n:p for n,_,p in BONES}
# Common CMU/BVH and 100STYLE aliases. Names are intentionally normalized case-insensitively.
ALIASES={
 'hips':'pelvis','hip':'pelvis','root':'root','spine':'spine','spine1':'spine1','spine2':'spine1','chest':'spine1','neck':'neck','head':'head',
 'leftupleg':'l_thigh','leftthigh':'l_thigh','leftleg':'l_calf','leftcalf':'l_calf','leftfoot':'l_foot','lefttoebase':'l_toe0','lefttoe0':'l_toe0',
 'rightupleg':'r_thigh','rightthigh':'r_thigh','rightleg':'r_calf','rightcalf':'r_calf','rightfoot':'r_foot','righttoebase':'r_toe0','righttoe0':'r_toe0',
 'leftshoulder':'l_clavicle','leftarm':'l_upperarm','leftupperarm':'l_upperarm','leftforearm':'l_forearm','lefthand':'l_hand',
 'rightshoulder':'r_clavicle','rightarm':'r_upperarm','rightupperarm':'r_upperarm','rightforearm':'r_forearm','righthand':'r_hand',
 'lclavicle':'l_clavicle','rclavicle':'r_clavicle','lupperarm':'l_upperarm','rupperarm':'r_upperarm','lforearm':'l_forearm','rforearm':'r_forearm',
 'lhand':'l_hand','rhand':'r_hand','lthigh':'l_thigh','rthigh':'r_thigh','lcalf':'l_calf','rcalf':'r_calf','lfoot':'l_foot','rfoot':'r_foot',
}
def normalize(s): return ''.join(c.lower() for c in s if c.isalnum())
def map_bvh_name(name): return ALIASES.get(normalize(name))
def sa_skeleton():
    return {'names':[x[0] for x in BONES],'ids':[x[1] for x in BONES],'parents':[x[2] for x in BONES]}
