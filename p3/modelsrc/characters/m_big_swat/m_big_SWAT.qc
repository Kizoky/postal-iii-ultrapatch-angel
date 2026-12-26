// Created by Crowbar 0.74

$modelname "characters/m_big_SWAT/M_Big_SWAT.mdl"

$upaxis Y

$bodygroup "TT_Pants_Bodies"
{
	studio "M_Big_SWAT_body.smd" "#m_big_SWAT_pants01_L0"
}
$model "TT_Pants_Heads"	"M_Big_SWAT_head.smd" "#m_big_SWAT_head01_L0"{
	eyeball "eye_0" "bip_head" -1.467 67.05 3.6 "eyeball_r" 1.8 0 "iris_unused" 0.81
	eyeball "eye_1" "bip_head" 1.467 67.05 3.6 "eyeball_l" 1.8 0 "iris_unused" 0.81

	flexfile "M_Big_SWAT_head.vta"
	{
		defaultflex frame 0
		flex "mouth_open" frame 1
	}

	flexcontroller mouth range 0 1 "mouth_open"

	%mouth_open = mouth_open
}

$bodygroup "Flesh_Right_Hand"
{
	blank
	studio "flesh_rightdown_hand_01.smd" "#flesh_rightdown_hand_01"
	studio "flesh_rightupper_hand_01.smd" "#flesh_rightupper_hand_01"
}
$bodygroup "Flesh_Left_Hand"
{
	blank
	studio "flesh_leftdown_hand_01.smd" "#flesh_leftdown_hand_01"
	studio "flesh_leftupper_hand_01.smd" "#flesh_leftupper_hand_01"
}
$bodygroup "Flesh_Right_Leg"
{
	blank
	studio "flesh_rightdown_leg_01.smd" "#flesh_rightdown_leg_01"
	studio "flesh_rightupper_leg_01.smd" "#flesh_rightupper_leg_01"
}
$bodygroup "Flesh_Left_Leg"
{
	blank
	studio "flesh_leftdown_leg_01.smd" "#flesh_leftdown_leg_01"
	studio "flesh_leftupper_leg_01.smd" "#flesh_leftupper_leg_01"
}
$bodygroup "Flesh_Head"
{
	blank
	studio "flesh_upper_head.smd" "#flesh_upper_head"
	studio "flesh_down_head.smd" "#flesh_down_head"
}
$bodygroup "Flesh_Torso"
{
	blank
	studio "flesh_upper_torso.smd" "#flesh_upper_torso"
	studio "flesh_down_torso.smd" "#flesh_down_torso"
}

$lod 10
{
	replacemodel "M_Big_SWAT_body.smd" "M_Big_SWAT_body_lod10.smd"
	replacemodel "M_Big_SWAT_head.smd" "M_Big_SWAT_head_lod10.smd"
	replacemodel "flesh_rightdown_hand_01.smd" "flesh_rightdown_hand_01_lod1.smd"
	replacemodel "flesh_rightupper_hand_01.smd" "flesh_rightupper_hand_01_lod1.smd"
	replacemodel "flesh_leftdown_hand_01.smd" "flesh_leftdown_hand_01_lod1.smd"
	replacemodel "flesh_leftupper_hand_01.smd" "flesh_leftupper_hand_01_lod1.smd"
	replacemodel "flesh_rightdown_leg_01.smd" "flesh_rightdown_leg_01_lod1.smd"
	replacemodel "flesh_rightupper_leg_01.smd" "flesh_rightupper_leg_01_lod1.smd"
	replacemodel "flesh_leftdown_leg_01.smd" "flesh_leftdown_leg_01_lod1.smd"
	replacemodel "flesh_leftupper_leg_01.smd" "flesh_leftupper_leg_01_lod1.smd"
	replacemodel "flesh_upper_head.smd" "flesh_upper_head_lod1.smd"
	replacemodel "flesh_down_head.smd" "flesh_down_head_lod1.smd"
	replacemodel "flesh_upper_torso.smd" "flesh_upper_torso_lod1.smd"
	replacemodel "flesh_down_torso.smd" "flesh_down_torso_lod1.smd"
	replacebone "bip_forward" "bip_head"
	nofacial
}
$lod 15
{
	replacemodel "M_Big_SWAT_body.smd" "M_Big_SWAT_body_lod15.smd"
	replacemodel "M_Big_SWAT_head.smd" "M_Big_SWAT_head_lod15.smd"
	replacemodel "flesh_rightdown_hand_01.smd" "flesh_rightdown_hand_01_lod2.smd"
	replacemodel "flesh_rightupper_hand_01.smd" "flesh_rightupper_hand_01_lod2.smd"
	replacemodel "flesh_leftdown_hand_01.smd" "flesh_leftdown_hand_01_lod2.smd"
	replacemodel "flesh_leftupper_hand_01.smd" "flesh_leftupper_hand_01_lod2.smd"
	replacemodel "flesh_rightdown_leg_01.smd" "flesh_rightdown_leg_01_lod2.smd"
	replacemodel "flesh_rightupper_leg_01.smd" "flesh_rightupper_leg_01_lod2.smd"
	replacemodel "flesh_leftdown_leg_01.smd" "flesh_leftdown_leg_01_lod2.smd"
	replacemodel "flesh_leftupper_leg_01.smd" "flesh_leftupper_leg_01_lod2.smd"
	replacemodel "flesh_upper_head.smd" "flesh_upper_head_lod2.smd"
	replacemodel "flesh_down_head.smd" "flesh_down_head_lod2.smd"
	replacemodel "flesh_upper_torso.smd" "flesh_upper_torso_lod2.smd"
	replacemodel "flesh_down_torso.smd" "flesh_down_torso_lod2.smd"
	replacebone "bip_forward" "bip_head"
	nofacial
}
$lod 20
{
	replacemodel "M_Big_SWAT_body.smd" "M_Big_SWAT_body_lod20.smd"
	replacemodel "M_Big_SWAT_head.smd" "M_Big_SWAT_head_lod20.smd"
	replacemodel "flesh_rightdown_hand_01.smd" "flesh_rightdown_hand_01_lod3.smd"
	replacemodel "flesh_rightupper_hand_01.smd" "flesh_rightupper_hand_01_lod3.smd"
	replacemodel "flesh_leftdown_hand_01.smd" "flesh_leftdown_hand_01_lod3.smd"
	replacemodel "flesh_leftupper_hand_01.smd" "flesh_leftupper_hand_01_lod3.smd"
	replacemodel "flesh_rightdown_leg_01.smd" "flesh_rightdown_leg_01_lod3.smd"
	replacemodel "flesh_rightupper_leg_01.smd" "flesh_rightupper_leg_01_lod3.smd"
	replacemodel "flesh_leftdown_leg_01.smd" "flesh_leftdown_leg_01_lod3.smd"
	replacemodel "flesh_leftupper_leg_01.smd" "flesh_leftupper_leg_01_lod3.smd"
	replacemodel "flesh_upper_head.smd" "flesh_upper_head_lod3.smd"
	replacemodel "flesh_down_head.smd" "flesh_down_head_lod3.smd"
	replacemodel "flesh_upper_torso.smd" "flesh_upper_torso_lod3.smd"
	replacemodel "flesh_down_torso.smd" "flesh_down_torso_lod3.smd"
	replacebone "bip_forward" "bip_head"
	nofacial
}
$lod 25
{
	replacemodel "M_Big_SWAT_body.smd" "M_Big_SWAT_body_lod25.smd"
	replacemodel "M_Big_SWAT_head.smd" "M_Big_SWAT_head_lod25.smd"
	replacemodel "flesh_rightdown_hand_01.smd" "flesh_rightdown_hand_01_lod4.smd"
	replacemodel "flesh_rightupper_hand_01.smd" "flesh_rightupper_hand_01_lod4.smd"
	replacemodel "flesh_leftdown_hand_01.smd" "flesh_leftdown_hand_01_lod4.smd"
	replacemodel "flesh_leftupper_hand_01.smd" "flesh_leftupper_hand_01_lod4.smd"
	replacemodel "flesh_rightdown_leg_01.smd" "flesh_rightdown_leg_01_lod4.smd"
	replacemodel "flesh_rightupper_leg_01.smd" "flesh_rightupper_leg_01_lod4.smd"
	replacemodel "flesh_leftdown_leg_01.smd" "flesh_leftdown_leg_01_lod4.smd"
	replacemodel "flesh_leftupper_leg_01.smd" "flesh_leftupper_leg_01_lod4.smd"
	replacemodel "flesh_upper_head.smd" "flesh_upper_head_lod4.smd"
	replacemodel "flesh_down_head.smd" "flesh_down_head_lod4.smd"
	replacemodel "flesh_upper_torso.smd" "flesh_upper_torso_lod4.smd"
	replacemodel "flesh_down_torso.smd" "flesh_down_torso_lod4.smd"
	replacebone "bip_forward" "bip_head"
	nofacial
}
$shadowlod
{
	replacemodel "M_Big_SWAT_body.smd" "M_Big_SWAT_body_lod25.smd"
	replacemodel "M_Big_SWAT_head.smd" "M_Big_SWAT_head_lod25.smd"
	replacemodel "flesh_rightdown_hand_01.smd" "flesh_rightdown_hand_01_lod5.smd"
	replacemodel "flesh_rightupper_hand_01.smd" "flesh_rightupper_hand_01_lod5.smd"
	replacemodel "flesh_leftdown_hand_01.smd" "flesh_leftdown_hand_01_lod5.smd"
	replacemodel "flesh_leftupper_hand_01.smd" "flesh_leftupper_hand_01_lod5.smd"
	replacemodel "flesh_rightdown_leg_01.smd" "flesh_rightdown_leg_01_lod5.smd"
	replacemodel "flesh_rightupper_leg_01.smd" "flesh_rightupper_leg_01_lod5.smd"
	replacemodel "flesh_leftdown_leg_01.smd" "flesh_leftdown_leg_01_lod5.smd"
	replacemodel "flesh_leftupper_leg_01.smd" "flesh_leftupper_leg_01_lod5.smd"
	replacemodel "flesh_upper_head.smd" "flesh_upper_head_lod5.smd"
	replacemodel "flesh_down_head.smd" "flesh_down_head_lod5.smd"
	replacemodel "flesh_upper_torso.smd" "flesh_upper_torso_lod5.smd"
	replacemodel "flesh_down_torso.smd" "flesh_down_torso_lod5.smd"
	replacebone "bip_forward" "bip_head"
	nofacial
}

$surfaceprop "flesh"

$contents "solid"

$illumposition 0 -3.401 35.389

$eyeposition 0 1.24 62.114

$opaque

$cdmaterials "models\characters\M_Big_SWAT\"
$cdmaterials "models\characters\eyes\"

$texturegroup "skinfamilies"
{
	{ "#Skin0" "template_skin"       "template_body"     "template_head"      }
	{ "#Skin1" "M_Big_SWAT_01_Skin"     "Swat_Body" "Swat_Head" }
}

$attachment "forward" "bip_forward" 0 0 0 rotate 0 0 0
$attachment "anim_attachment_RH" "bip_hand_R" 0 0 0 rotate 0 0 0
$attachment "RagdollPosition" "bip_hand_R" -3.6 -1.8 0 rotate -90 0 0
$attachment "ItemSlotS" "bip_index_0_L" 0 0 0 rotate 0 0 0
$attachment "ItemSlotP" "bip_index_0_R" 0 0 0 rotate 0 0 0
$attachment "m_big_tt_pants01_L0.Pin1" "bip_spine_2" 5.13 2.46 7.58 rotate 20 -17 -24
$attachment "m_big_tt_pants01_L0.Pin2" "bip_spine_2" -4.32 4.26 6.86 rotate -14 8 -38
$attachment "m_big_tt_pants01_L0.Bracelet1" "bip_Hand_Rotate1_L" 2.43 0.08 0.13 rotate 1.99 11.92 167.6
$attachment "m_big_tt_pants01_L0.Bracelet2" "bip_Hand_Rotate1_R" -1.86 0.09 -0.07 rotate 0.87 9.01 -15.36
$attachment "m_big_head01_L0.Hair" "bip_head" 0 0 0.01 rotate 0 0 0
$attachment "M_Big_SWAT_head.Masks" "bip_head" 0 2.36 -0.39 rotate 0 0 -3.28
$attachment "eyes" "bip_head" 0 -2 1.16 rotate -90 -90 0

$cbox 0 0 0 0 0 0

$bbox -13 -13 0 13 13 72

$hboxset "p3_M_Big"
$hbox 1 "bip_head" -3.6 -2.25 -2.61 3.6 5.4 4.59
$hbox 3 "bip_pelvis" -8.55 -2.7 -2.7 8.55 4.5 8.55
$hbox 3 "bip_spine_0" -9 -0.45 -2.7 9 4.95 9.99
$hbox 2 "bip_spine_1" -8.55 -0.45 -4.95 8.55 5.85 8.459999
$hbox 2 "bip_spine_2" -8.099999 1.35 -4.95 8.099999 4.5 8.55
$hbox 2 "bip_spine_3" -8.099999 -0.45 -4.95 8.099999 4.95 5.76
$hbox 4 "bip_upperArm_L" -0.9 -3.33 -2.25 11.7 3.33 2.25
$hbox 4 "bip_lowerArm_L" -0.45 -2.52 -2.25 10.799999 2.52 2.25
$hbox 4 "bip_hand_L" -0.9 -0.45 -2.025 4.05 0.27 2.025
$hbox 5 "bip_upperArm_R" -0.9 -3.33 -2.25 11.7 3.33 2.25
$hbox 5 "bip_lowerArm_R" -0.45 -2.52 -2.25 10.799999 2.52 2.25
$hbox 5 "bip_hand_R" -4.05 -0.45 -2.025 0.9 0.27 2.025
$hbox 6 "bip_hip_L" -0.9 -2.97 -2.7 14.4 2.7 2.52
$hbox 6 "bip_knee_L" -0.9 -2.25 -2.475 14.849999 2.25 1.575
$hbox 6 "bip_foot_L" -2.295 2.25 -6.3 2.655 4.5 1.35
$hbox 7 "bip_hip_R" -0.9 -2.97 -2.7 14.4 2.7 2.52
$hbox 7 "bip_knee_R" -0.9 -2.25 -2.475 14.849999 2.25 1.575
$hbox 7 "bip_foot_R" -2.295 -4.5 -1.35 2.655 -2.25 6.3
$skipboneinbbox

$definebone "bip_pelvis" "" 0 35.358879 -0.497761 0 0 0 0 0 0 0 0 0
$definebone "bip_spine_0" "bip_pelvis" 0 4.784428 0.452498 0 0 0 0 0 0 0 0 0
$definebone "bip_spine_1" "bip_spine_0" 0 5.28397 -0.140791 0 0 0 0 0 0 0 0 0
$definebone "bip_spine_2" "bip_spine_1" 0 5.031776 -0.640138 0 0 0 0 0 0 0 0 0
$definebone "bip_spine_3" "bip_spine_2" 0 4.673538 -0.307327 0 0 0 0 0 0 0 0 0
$definebone "bip_collar_L" "bip_spine_3" 3.59574 1.587238 -0.728627 0 -9.00002 179.999978 0 0 0 0 0 0
$definebone "bip_upperArm_L" "bip_collar_L" 4.360096 -0.284065 0.235373 -5.666152 39.499995 0 0 0 0 0 0 0
$definebone "bip_lowerArm_L" "bip_upperArm_L" 12.157667 -0.000172 0.000021 14.026123 -0.000011 0 0 0 0 0 0 0
$definebone "bip_hand_L" "bip_lowerArm_L" 11.034145 -0.013783 0.008043 -3.080565 21.109306 10.369331 0 0 0 0 0 0
$definebone "bip_hip_L" "bip_pelvis" 4.983287 -2.191895 1.750292 -1.245188 -83.951105 -6.435269 0 0 0 0 0 0
$definebone "bip_knee_L" "bip_hip_L" 15.189117 0 0 8.107381 0.179641 0.025336 0 0 0 0 0 0
$definebone "bip_Hand_Rotate1_L" "bip_lowerArm_L" 7.582804 0.000134 0.000023 0 -0.000007 10.369333 0 0 0 0 0 0
$definebone "bip_neck" "bip_spine_3" 0 3.91597 0.156636 0 0 0 0 0 0 0 0 0
$definebone "bip_head" "bip_neck" 0 5.062798 1.053784 0 0 0 0 0 0 0 0 0
$definebone "bip_hip_R" "bip_pelvis" -4.983277 -2.191883 1.750292 -1.245215 -96.048893 6.435269 0 0 0 0 0 0
$definebone "bip_knee_R" "bip_hip_R" 15.189137 0 0 8.107387 -0.179758 -0.025353 0 0 0 0 0 0
$definebone "bip_foot_R" "bip_knee_R" 13.673983 0 0 -0.708332 96.159658 -6.157806 0 0 0 0 0 0
$definebone "bip_foot_L" "bip_knee_L" 13.673997 0 0 0.708331 83.840463 173.842193 0 0 0 0 0 0
$definebone "bip_collar_R" "bip_spine_3" -3.595741 1.587124 -0.728626 0 9.00002 0 0 0 0 0 0 0
$definebone "bip_upperArm_R" "bip_collar_R" -4.360031 0.284355 -0.235374 5.666149 -140.499997 90.000009 0 0 0 0 0 0
$definebone "bip_lowerArm_R" "bip_upperArm_R" 12.157881 0 0 -0.072019 13.984434 0.00005 0 0 0 0 0 0
$definebone "bip_hand_R" "bip_lowerArm_R" 11.034043 0 -0.000004 -21.14923 176.738398 101.562304 0 0 0 0 0 0
$definebone "bip_Hand_Rotate1_R" "bip_lowerArm_R" 7.582649 0.005517 -0.009533 -0.072 -179.958314 100.369329 0 0 0 0 0 0
$definebone "Elbow_R" "bip_lowerArm_R" -0.000004 0 -0.000004 -0.071463 173.028622 90.008793 0 0 0 0 0 0
$definebone "bip_Arm_Rotate1_R" "bip_upperArm_R" 6.561537 0 0.000004 0.000009 180.000005 90.000009 0 0 0 0 0 0
$definebone "bip_Arm_Rotate_R" "bip_upperArm_R" 3.528469 0 0.000004 0.000009 180.000005 90.000009 0 0 0 0 0 0
$definebone "bip_Hand_Rotate_L" "bip_lowerArm_L" 4.549799 0.000179 0.000029 0 -0.000007 5.184637 0 0 0 0 0 0
$definebone "bip_index_0_R" "bip_hand_R" -4.085363 0.752659 1.495339 5.780343 2.164288 -10.999074 0 0 0 0 0 0
$definebone "bip_index_1_R" "bip_index_0_R" -2.175856 0 0 0.000001 29.104321 -0.000001 0 0 0 0 0 0
$definebone "bip_middle_0_R" "bip_hand_R" -4.493734 0.66964 0.332165 -1.15411 7.849351 -5.829678 0 0 0 0 0 0
$definebone "bip_middle_1_R" "bip_middle_0_R" -2.218443 -0.146061 0 0 17.006937 -0.000006 0 0 0 0 0 0
$definebone "bip_ring_0_R" "bip_hand_R" -4.198275 0.34634 -0.995903 -6.719539 12.289378 -9.923918 0 0 0 0 0 0
$definebone "bip_ring_1_R" "bip_ring_0_R" -2.15946 -0.108795 0 -0.000004 14.570153 -0.000005 0 0 0 0 0 0
$definebone "bip_pinky_0_R" "bip_hand_R" -3.769325 -0.423504 -2.05133 -16.560955 8.119041 -21.664392 0 0 0 0 0 0
$definebone "bip_pinky_1_R" "bip_pinky_0_R" -1.763649 -0.144875 0 -0.000005 27.290215 -0.000008 0 0 0 0 0 0
$definebone "bip_thumb_0_R" "bip_hand_R" -1.524441 -0.468243 2.26664 40.74453 13.104411 -18.919132 0 0 0 0 0 0
$definebone "bip_thumb_1_R" "bip_thumb_0_R" -2.133009 -0.285654 -0.256191 -21.965998 0.000013 0.000003 0 0 0 0 0 0
$definebone "bip_Hand_Rotate_R" "bip_lowerArm_R" 4.549587 0.00331 -0.005718 -0.072 -179.958314 95.184628 0 0 0 0 0 0
$definebone "bip_thumb_0_L" "bip_hand_L" 1.524393 0.468224 -2.266637 40.744527 13.104413 -18.919132 0 0 0 0 0 0
$definebone "bip_thumb_1_L" "bip_thumb_0_L" 2.133001 0.285662 0.256186 -21.966003 0.000009 0.000006 0 0 0 0 0 0
$definebone "bip_pinky_0_L" "bip_hand_L" 3.769283 0.423508 2.051326 -16.560943 8.119037 -21.66439 0 0 0 0 0 0
$definebone "bip_pinky_1_L" "bip_pinky_0_L" 1.763653 0.144886 -0.000014 -0.000001 27.290215 -0.000001 0 0 0 0 0 0
$definebone "bip_Pelvis_R" "bip_hip_R" 2.251942 0 -0.279731 6.423288 90.367405 3.280624 0 0 0 0 0 0
$definebone "bip_ring_0_L" "bip_hand_L" 4.19824 -0.346348 0.995904 -6.719533 12.289376 -9.923922 0 0 0 0 0 0
$definebone "bip_ring_1_L" "bip_ring_0_L" 2.159445 0.108788 0 0.000001 14.570148 -0.000004 0 0 0 0 0 0
$definebone "bip_Arm_Rotate_L" "bip_upperArm_L" 3.528458 -0.000011 0.000002 0.000001 -0.000007 0 0 0 0 0 0 0
$definebone "bip_Arm_Rotate1_L" "bip_upperArm_L" 6.561466 -0.000011 0.000009 0.000001 -0.000007 0 0 0 0 0 0 0
$definebone "Elbow_L" "bip_lowerArm_L" -0.000002 0 0 -7.013059 -0.000005 -0.000002 0 0 0 0 0 0
$definebone "bip_index_0_L" "bip_hand_L" 4.085302 -0.752663 -1.495342 5.780342 2.16429 -10.999077 0 0 0 0 0 0
$definebone "bip_index_1_L" "bip_index_0_L" 2.175852 -0.000004 0 0 29.104317 -0.000002 0 0 0 0 0 0
$definebone "bip_middle_0_L" "bip_hand_L" 4.493698 -0.669628 -0.332168 -1.154108 7.849349 -5.829678 0 0 0 0 0 0
$definebone "bip_middle_1_L" "bip_middle_0_L" 2.218452 0.146049 0.000001 0.000002 17.006934 -0.000006 0 0 0 0 0 0
$definebone "bip_Pelvis_L" "bip_hip_L" 2.251942 -0.000002 -0.279731 -6.423288 89.632593 -176.71937 0 0 0 0 0 0
$definebone "bip_forward" "bip_head" 0 0 4.5 -90.000003 -90.000003 0 0 0 0 0 0 0

$bonemerge "bip_pelvis"
$bonemerge "bip_spine_0"
$bonemerge "bip_spine_1"
$bonemerge "bip_spine_2"
$bonemerge "bip_spine_3"
$bonemerge "bip_collar_R"
$bonemerge "bip_upperArm_R"
$bonemerge "bip_lowerArm_R"
$bonemerge "bip_hand_R"


$ikchain "rhand" "bip_hand_R" knee 0 0 0
$ikchain "lhand" "bip_hand_L" knee 0 0 0
$ikchain "rfoot" "bip_foot_R" knee 0 0 0
$ikchain "lfoot" "bip_foot_L" knee 0 0 0

$ikautoplaylock "lfoot" 1 0.1
$ikautoplaylock "rfoot" 1 0.1

$sequence "ragdoll" {
	"m_big_tt_pants_anims\ragdoll.smd"
	activity "ACT_DIERAGDOLL" 1
	fadein 0.2
	fadeout 0.2
	fps 24
	ikrule "rhand" release contact 0 fakeorigin 0 0 0 fakerotate 0 0 0 floor 0 height 0 radius 0 range 0 0 0 0 target 0
	ikrule "lhand" release contact 0 fakeorigin 0 0 0 fakerotate 0 0 0 floor 0 height 0 radius 0 range 0 0 0 0 target 1
	ikrule "rfoot" release contact 0 fakeorigin 0 0 0 fakerotate 0 0 0 floor 0 height 0 radius 0 range 0 0 0 0 target 2
	ikrule "lfoot" release contact 0 fakeorigin 0 0 0 fakerotate 0 0 0 floor 0 height 0 radius 0 range 0 0 0 0 target 3
}

$includemodel "characters/M_Big_TT_Pants/REAL_M_Big_TT_Pants_Animations.mdl"

$collisionjoints "m_big_tt_pants_physics.smd"
{
	$mass 150
	$inertia 2
	$damping 0.33
	$rotdamping 1.95
	$rootbone "bip_pelvis"

	$jointdamping "bip_pelvis" 0.01
	$jointinertia "bip_pelvis" 2.1
	$jointrotdamping "bip_pelvis" 0.4

	$jointdamping "bip_spine_2" 0.25
	$jointinertia "bip_spine_2" 2.3
	$jointrotdamping "bip_spine_2" 2.65
	$jointconstrain "bip_spine_2" x limit -23 48 0
	$jointconstrain "bip_spine_2" y limit -10 44 0
	$jointconstrain "bip_spine_2" z limit -25 25 0

	$jointdamping "bip_upperArm_R" 0.32
	$jointinertia "bip_upperArm_R" 2.1
	$jointrotdamping "bip_upperArm_R" 2.5
	$jointconstrain "bip_upperArm_R" x limit -32 49 0
	$jointconstrain "bip_upperArm_R" y limit -84 35 0
	$jointconstrain "bip_upperArm_R" z limit -8 79 0

	$jointmassbias "bip_hip_L" 2
	$jointdamping "bip_hip_L" 0.12
	$jointconstrain "bip_hip_L" x limit -19 15 0
	$jointconstrain "bip_hip_L" y limit -77 12 0
	$jointconstrain "bip_hip_L" z limit -10 30 0

	$jointdamping "bip_hip_R" 0.28
	$jointrotdamping "bip_hip_R" 1.4
	$jointconstrain "bip_hip_R" x limit -21 15 0
	$jointconstrain "bip_hip_R" y limit -77 1 0
	$jointconstrain "bip_hip_R" z limit -30 8 0

	$jointmassbias "bip_knee_R" 2
	$jointdamping "bip_knee_R" 0.21
	$jointrotdamping "bip_knee_R" 2.3
	$jointconstrain "bip_knee_R" x limit 1 1 0
	$jointconstrain "bip_knee_R" y limit -3 91 0
	$jointconstrain "bip_knee_R" z limit 1 1 0

	$jointmassbias "bip_lowerArm_R" 2
	$jointdamping "bip_lowerArm_R" 0.18
	$jointrotdamping "bip_lowerArm_R" 2.8
	$jointconstrain "bip_lowerArm_R" x limit 1 1 0
	$jointconstrain "bip_lowerArm_R" y limit 0 0 0
	$jointconstrain "bip_lowerArm_R" z limit -12 124 0

	$jointmassbias "bip_head" 2
	$jointdamping "bip_head" 0.26
	$jointconstrain "bip_head" x limit -26 37 0
	$jointconstrain "bip_head" y limit -16 28 0
	$jointconstrain "bip_head" z limit -19 23 0

	$jointmassbias "bip_knee_L" 2
	$jointdamping "bip_knee_L" 0.3
	$jointconstrain "bip_knee_L" x limit -1 3 0
	$jointconstrain "bip_knee_L" y limit -3 93 0
	$jointconstrain "bip_knee_L" z limit 0 0 0

	$jointmassbias "bip_foot_L" 4
	$jointdamping "bip_foot_L" 0.39
	$jointconstrain "bip_foot_L" x limit -10 22 0
	$jointconstrain "bip_foot_L" y limit -19 19 0
	$jointconstrain "bip_foot_L" z limit -17 24 0

	$jointrotdamping "bip_upperArm_L" 1.6
	$jointconstrain "bip_upperArm_L" x limit -55 48 0
	$jointconstrain "bip_upperArm_L" y limit -19 82 0
	$jointconstrain "bip_upperArm_L" z limit -79 28 0

	$jointmassbias "bip_lowerArm_L" 2
	$jointdamping "bip_lowerArm_L" 0.23
	$jointrotdamping "bip_lowerArm_L" 2.65
	$jointconstrain "bip_lowerArm_L" x limit -3 8 0
	$jointconstrain "bip_lowerArm_L" y limit -17 106 0
	$jointconstrain "bip_lowerArm_L" z limit -1 -1 0

	$jointmassbias "bip_hand_L" 4
	$jointrotdamping "bip_hand_L" 1.4
	$jointconstrain "bip_hand_L" x limit -55 53 0
	$jointconstrain "bip_hand_L" y limit -12 8 0
	$jointconstrain "bip_hand_L" z limit -28 44 0

	$jointmassbias "bip_hand_R" 4
	$jointdamping "bip_hand_R" 0.25
	$jointrotdamping "bip_hand_R" 1.75
	$jointconstrain "bip_hand_R" x limit -37 30 0
	$jointconstrain "bip_hand_R" y limit -8 12 0
	$jointconstrain "bip_hand_R" z limit -35 20 0

	$jointmassbias "bip_foot_R" 4
	$jointconstrain "bip_foot_R" x limit -32 32 0
	$jointconstrain "bip_foot_R" y limit -19 23 0
	$jointconstrain "bip_foot_R" z limit -17 17 6

	$jointcollide "bip_upperArm_L" "bip_spine_2"
	$jointcollide "bip_lowerArm_L" "bip_hip_L"
	$jointcollide "bip_lowerArm_L" "bip_pelvis"
	$jointcollide "bip_lowerArm_L" "bip_spine_2"
	$jointcollide "bip_lowerArm_L" "bip_head"
	$jointcollide "bip_lowerArm_L" "bip_lowerArm_R"
	$jointcollide "bip_lowerArm_L" "bip_hand_R"
	$jointcollide "bip_hand_L" "bip_hip_L"
	$jointcollide "bip_hand_L" "bip_pelvis"
	$jointcollide "bip_hand_L" "bip_spine_2"
	$jointcollide "bip_hand_L" "bip_head"
	$jointcollide "bip_hand_L" "bip_hand_R"
	$jointcollide "bip_upperArm_R" "bip_spine_2"
	$jointcollide "bip_lowerArm_R" "bip_hip_R"
	$jointcollide "bip_lowerArm_R" "bip_pelvis"
	$jointcollide "bip_lowerArm_R" "bip_spine_2"
	$jointcollide "bip_lowerArm_R" "bip_head"
	$jointcollide "bip_hand_R" "bip_hip_R"
	$jointcollide "bip_hand_R" "bip_pelvis"
	$jointcollide "bip_hand_R" "bip_spine_2"
	$jointcollide "bip_hand_R" "bip_head"
	$jointcollide "bip_hip_R" "bip_hip_L"
	$jointcollide "bip_hip_R" "bip_knee_L"
	$jointcollide "bip_hip_R" "bip_foot_L"
	$jointcollide "bip_knee_R" "bip_hip_L"
	$jointcollide "bip_knee_R" "bip_knee_L"
	$jointcollide "bip_knee_R" "bip_foot_L"
	$jointcollide "bip_foot_R" "bip_hip_L"
	$jointcollide "bip_foot_R" "bip_knee_L"
	$jointcollide "bip_foot_R" "bip_foot_L"
}
$bolton "Bolton0" "Masks" "m_big_swat_mask"
$bolton "Bolton1" "Masks" "m_big_swat_mask_up"
$prefab "default_big_swat" "#Skin1" "Bolton0" "#m_big_SWAT_pants01_L0" "#m_big_SWAT_head01_L0"
$prefab "default_big_swat_maskup" "#Skin1" "Bolton1" "#m_big_SWAT_pants01_L0" "#m_big_SWAT_head01_L0"
