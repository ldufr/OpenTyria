-- The map bitmaps have one bit per map id. The client knows about 898 maps
-- but they held 256 bits. They now hold 1024 bits (128 bytes) like the
-- arrays of MAP_UPDATE_UNLOCKED_LIST. Pad the existing ones with zeros so
-- every row has the new size.
UPDATE characters SET unlocked_maps = unhex(hex(unlocked_maps) || hex(zeroblob(128 - length(unlocked_maps))))
    WHERE unlocked_maps IS NOT NULL AND length(unlocked_maps) < 128;
UPDATE characters SET completed_missions_nm = unhex(hex(completed_missions_nm) || hex(zeroblob(128 - length(completed_missions_nm))))
    WHERE completed_missions_nm IS NOT NULL AND length(completed_missions_nm) < 128;
UPDATE characters SET completed_bonuses_nm = unhex(hex(completed_bonuses_nm) || hex(zeroblob(128 - length(completed_bonuses_nm))))
    WHERE completed_bonuses_nm IS NOT NULL AND length(completed_bonuses_nm) < 128;
UPDATE characters SET completed_missions_hm = unhex(hex(completed_missions_hm) || hex(zeroblob(128 - length(completed_missions_hm))))
    WHERE completed_missions_hm IS NOT NULL AND length(completed_missions_hm) < 128;
UPDATE characters SET completed_bonuses_hm = unhex(hex(completed_bonuses_hm) || hex(zeroblob(128 - length(completed_bonuses_hm))))
    WHERE completed_bonuses_hm IS NOT NULL AND length(completed_bonuses_hm) < 128;
