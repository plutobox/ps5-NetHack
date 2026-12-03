
des.level_init({ style = "solidfill", fg = " " });
des.level_flags("mazelevel", "noflip",
                "nomongen", "nodeathdrops", "noautosearch");

des.map([[
--------------
|............|
|............|
|............|
|............|
|............|
|............|
--------------
]]);


des.region(selection.area(01,01, 73, 16), "lit");

des.stair({ dir = "up", coord = { 2,2 } });

local stairs_hint;
if tutorial_controls == "dualsense" then
   stairs_hint = "Stand on the stairs, press Cross, and choose Go up the stairs.";
elseif tutorial_controls == "payload" then
   stairs_hint = "Stand on the stairs and press L1 to go up.";
else
   stairs_hint = "Use '" .. nh.eckey("up") .. "' to go up the stairs";
end
des.engraving({ coord = { 1,1 }, type = "burn", text = stairs_hint, degrade = false });


des.trap({ type = "magic portal", coord = { 11,5 }, seen = true });

des.non_diggable();
