// written by proto04/generate.py from the message definitions of Armagetron Advanced 0.4; do not edit

static nProtoField const s_Network_Ack[] = {
    { "ack_ids", 1, nProtoField::UInt32, true, -1, 0, "" },
    { "legacy_message_end_marker", 20000, nProtoField::Marker, false, -1, 0, "" },
};
static nProtoField const s_Network_Connection[] = {
    { "hostname", 1, nProtoField::String, false, -1, 0, "" },
    { "port", 2, nProtoField::Int32, false, -1, 0, "" },
    { "legacy_message_end_marker", 20000, nProtoField::Marker, false, -1, 0, "" },
};
static nProtoField const s_Network_LoginDenied[] = {
    { "reason", 1, nProtoField::String, false, -1, 0, "" },
    { "forward_to", 2, nProtoField::Message, false, 1, 0, "" },
    { "legacy_message_end_marker", 20000, nProtoField::Marker, false, -1, 0, "" },
};
static nProtoField const s_Network_LoginIgnored[] = {
    { "legacy_message_end_marker", 20000, nProtoField::Marker, false, -1, 0, "" },
};
static nProtoField const s_Network_VersionSync[] = {
    { "min", 1, nProtoField::Int32, false, -1, 0, "" },
    { "max", 2, nProtoField::Int32, false, -1, 0, "" },
    { "legacy_message_end_marker", 20000, nProtoField::Marker, false, -1, 0, "" },
};
static nProtoField const s_Network_MD5Raw[] = {
    { "a", 1, nProtoField::SFixed32, false, -1, 0, "" },
    { "b", 2, nProtoField::SFixed32, false, -1, 0, "" },
    { "c", 3, nProtoField::SFixed32, false, -1, 0, "" },
    { "d", 4, nProtoField::SFixed32, false, -1, 0, "" },
    { "legacy_message_end_marker", 20000, nProtoField::Marker, false, -1, 0, "" },
};
static nProtoField const s_Network_Hash[] = {
    { "md5_raw", 1, nProtoField::Message, false, 5, 0, "" },
    { "legacy_message_end_marker", 20000, nProtoField::Marker, false, -1, 0, "" },
};
static nProtoField const s_Network_EncodingOptions[] = {
    { "diff_compression", 1, nProtoField::Bool, false, -1, 1, "" },
    { "zip_compression", 2, nProtoField::Bool, false, -1, 0, "" },
};
static nProtoField const s_Network_LoginAccepted[] = {
    { "net_id", 1, nProtoField::UInt32, false, -1, 0, "" },
    { "version", 2, nProtoField::Message, false, 4, 0, "" },
    { "address", 3, nProtoField::String, false, -1, 0, "" },
    { "token", 4, nProtoField::Message, false, 6, 0, "" },
    { "legacy_message_end_marker", 20000, nProtoField::Marker, false, -1, 0, "" },
    { "options", 5, nProtoField::Message, false, 7, 0, "" },
};
static nProtoField const s_Network_Logout[] = {
    { "my_id", 200, nProtoField::UInt32, false, -1, 0, "" },
    { "legacy_message_end_marker", 20000, nProtoField::Marker, false, -1, 0, "" },
};
static nProtoField const s_Network_ConsoleMessage[] = {
    { "message", 1, nProtoField::String, false, -1, 0, "" },
    { "legacy_message_end_marker", 20000, nProtoField::Marker, false, -1, 0, "" },
};
static nProtoField const s_Network_CenterMessage[] = {
    { "message", 1, nProtoField::String, false, -1, 0, "" },
    { "legacy_message_end_marker", 20000, nProtoField::Marker, false, -1, 0, "" },
};
static nProtoField const s_Network_VersionControl[] = {
    { "version", 1, nProtoField::Message, false, 4, 0, "" },
    { "legacy_message_end_marker", 20000, nProtoField::Marker, false, -1, 0, "" },
};
static nProtoField const s_Network_IDBlock[] = {
    { "start", 1, nProtoField::UInt32, false, -1, 0, "" },
    { "length", 2, nProtoField::UInt32, false, -1, 1, "" },
    { "legacy_message_end_marker", 20000, nProtoField::Marker, false, -1, 0, "" },
};
static nProtoField const s_Network_GrantIDs[] = {
    { "blocks", 1, nProtoField::Message, true, 13, 0, "" },
    { "legacy_message_end_marker", 20000, nProtoField::Marker, false, -1, 0, "" },
};
static nProtoField const s_Network_DestroyObjects[] = {
    { "ids", 1, nProtoField::UInt32, true, -1, 0, "" },
    { "legacy_message_end_marker", 20000, nProtoField::Marker, false, -1, 0, "" },
};
static nProtoField const s_Network_ReadyObjects[] = {
    { "legacy_message_end_marker", 20000, nProtoField::Marker, false, -1, 0, "" },
};
static nProtoField const s_Network_ClearObjects[] = {
    { "legacy_message_end_marker", 20000, nProtoField::Marker, false, -1, 0, "" },
};
static nProtoField const s_Network_SyncAck[] = {
    { "token", 1, nProtoField::UInt32, false, -1, 0, "" },
    { "legacy_message_end_marker", 20000, nProtoField::Marker, false, -1, 0, "" },
};
static nProtoField const s_Network_Sync[] = {
    { "timeout", 2, nProtoField::Float, false, -1, 0, "" },
    { "sync_netobjects", 3, nProtoField::Bool, false, -1, 0, "" },
    { "token", 1, nProtoField::UInt32, false, -1, 0, "" },
    { "legacy_message_end_marker", 20000, nProtoField::Marker, false, -1, 0, "" },
};
static nProtoField const s_Network_PasswordRequest[] = {
    { "nonce", 1, nProtoField::Message, false, 6, 0, "" },
    { "username_raw", 2, nProtoField::String, false, -1, 0, "" },
    { "message", 3, nProtoField::String, false, -1, 0, "" },
    { "fail_last", 4, nProtoField::Bool, false, -1, 1, "" },
    { "method", 5, nProtoField::String, false, -1, 0, "bmd5" },
    { "prefix_raw", 6, nProtoField::String, false, -1, 0, "" },
    { "suffix_raw", 7, nProtoField::String, false, -1, 0, "" },
    { "legacy_message_end_marker", 20000, nProtoField::Marker, false, -1, 0, "" },
};
static nProtoField const s_Network_SmallServerInfoBase[] = {
    { "port", 1, nProtoField::Int32, false, -1, 0, "" },
    { "hostname", 2, nProtoField::String, false, -1, 0, "" },
    { "legacy_message_end_marker", 20000, nProtoField::Marker, false, -1, 0, "" },
};
static nProtoField const s_Network_SmallServerInfo[] = {
    { "base", 1, nProtoField::Message, false, 21, 0, "" },
    { "transaction", 2, nProtoField::Int32, false, -1, 0, "" },
    { "legacy_message_end_marker", 20000, nProtoField::Marker, false, -1, 0, "" },
};
static nProtoField const s_Network_SettingsDigest[] = {
    { "flags", 1, nProtoField::UInt32, false, -1, 0, "" },
    { "min_play_time_total", 2, nProtoField::Int32, false, -1, 0, "" },
    { "min_play_time_online", 3, nProtoField::Int32, false, -1, 0, "" },
    { "min_play_time_team", 4, nProtoField::Int32, false, -1, 0, "" },
    { "cycle_delay", 5, nProtoField::Float, false, -1, 0, "" },
    { "acceleration", 6, nProtoField::Float, false, -1, 0, "" },
    { "rubber_wall_hump", 7, nProtoField::Float, false, -1, 0, "" },
    { "rubber_hit_wall_ratio", 8, nProtoField::Float, false, -1, 0, "" },
    { "walls_length", 9, nProtoField::Float, false, -1, 0, "" },
    { "legacy_message_end_marker", 20000, nProtoField::Marker, false, -1, 0, "" },
};
static nProtoField const s_Network_BigServerInfo[] = {
    { "base", 1, nProtoField::Message, false, 21, 0, "" },
    { "name", 2, nProtoField::String, false, -1, 0, "" },
    { "users", 3, nProtoField::Int32, false, -1, 0, "" },
    { "version", 4, nProtoField::Message, false, 4, 0, "" },
    { "release", 5, nProtoField::String, false, -1, 0, "" },
    { "max_users", 6, nProtoField::Int32, false, -1, 0, "" },
    { "usernames", 7, nProtoField::String, false, -1, 0, "" },
    { "options", 8, nProtoField::String, false, -1, 0, "" },
    { "url", 9, nProtoField::String, false, -1, 0, "" },
    { "global_ids", 10, nProtoField::String, false, -1, 0, "" },
    { "settings", 11, nProtoField::Message, false, 23, 0, "" },
    { "legacy_message_end_marker", 20000, nProtoField::Marker, false, -1, 0, "" },
};
static nProtoField const s_Network_Config[] = {
    { "name", 1, nProtoField::String, false, -1, 0, "" },
    { "int_value", 2, nProtoField::SInt32, false, -1, 0, "" },
    { "string_value", 3, nProtoField::String, false, -1, 0, "" },
    { "float_value", 4, nProtoField::Float, false, -1, 0, "" },
};
static nProtoField const s_Engine_Chat[] = {
    { "player_id", 1, nProtoField::UInt32, false, -1, 0, "" },
    { "chat_line", 2, nProtoField::String, false, -1, 0, "" },
    { "legacy_message_end_marker", 20000, nProtoField::Marker, false, -1, 0, "" },
};
static nProtoField const s_Network_NetObjectSync[] = {
    { "object_id", 1, nProtoField::UInt32, false, -1, 0, "" },
    { "owner_id", 2, nProtoField::UInt32, false, -1, 0, "" },
    { "legacy_create_end", 20000, nProtoField::Marker, false, -1, 0, "" },
    { "legacy_sync_end", 20001, nProtoField::Marker, false, -1, 0, "" },
};
static nProtoField const s_Tools_ShortColor[] = {
    { "r", 1, nProtoField::UInt32, false, -1, 0, "" },
    { "g", 2, nProtoField::UInt32, false, -1, 0, "" },
    { "b", 3, nProtoField::UInt32, false, -1, 0, "" },
    { "legacy_message_end_marker", 20000, nProtoField::Marker, false, -1, 0, "" },
};
static nProtoField const s_Engine_PlayerNetIDSync[] = {
    { "base", 1, nProtoField::Message, false, 27, 0, "" },
    { "legacy_create_end", 20000, nProtoField::Marker, false, -1, 0, "" },
    { "color", 2, nProtoField::Message, false, 28, 0, "" },
    { "ping_charity", 3, nProtoField::UInt32, false, -1, 0, "" },
    { "player_name", 4, nProtoField::String, false, -1, 0, "" },
    { "ping", 5, nProtoField::Float, false, -1, 0, "" },
    { "flags", 6, nProtoField::UInt32, false, -1, 0, "" },
    { "score", 7, nProtoField::SInt32, false, -1, 0, "" },
    { "disconnected", 8, nProtoField::Bool, false, -1, 0, "" },
    { "next_team_id", 9, nProtoField::UInt32, false, -1, 0, "" },
    { "current_team_id", 10, nProtoField::UInt32, false, -1, 0, "" },
    { "favorite_number_of_players_per_team", 11, nProtoField::Int32, false, -1, 0, "" },
    { "name_team_after_me", 12, nProtoField::Bool, false, -1, 0, "" },
    { "team_name", 13, nProtoField::String, false, -1, 0, "" },
    { "legacy_sync_end", 20001, nProtoField::Marker, false, -1, 0, "" },
    { "ready", 20, nProtoField::Bool, false, -1, 0, "" },
    { "invitations_changed", 21, nProtoField::Bool, false, -1, 0, "" },
    { "invitation_team_ids", 22, nProtoField::UInt32, true, -1, 0, "" },
};
static nProtoField const s_Engine_PlayerRemoved[] = {
    { "player_id", 1, nProtoField::UInt32, false, -1, 0, "" },
    { "legacy_message_end_marker", 20000, nProtoField::Marker, false, -1, 0, "" },
};
static nProtoField const s_Engine_TimerSync[] = {
    { "base", 1, nProtoField::Message, false, 27, 0, "" },
    { "legacy_create_end", 20000, nProtoField::Marker, false, -1, 0, "" },
    { "time", 2, nProtoField::Float, false, -1, 0, "" },
    { "speed", 3, nProtoField::Float, false, -1, 0, "" },
    { "legacy_sync_end", 20001, nProtoField::Marker, false, -1, 0, "" },
    { "start_time", 4, nProtoField::Double, false, -1, 0, "" },
};
static nProtoField const s_Engine_TeamSync[] = {
    { "base", 1, nProtoField::Message, false, 27, 0, "" },
    { "legacy_create_end", 20000, nProtoField::Marker, false, -1, 0, "" },
    { "color", 2, nProtoField::Message, false, 28, 0, "" },
    { "name", 3, nProtoField::String, false, -1, 0, "" },
    { "max_players", 4, nProtoField::Int32, false, -1, 0, "" },
    { "max_imbalance", 5, nProtoField::Int32, false, -1, 0, "" },
    { "score", 6, nProtoField::SInt32, false, -1, 0, "" },
    { "legacy_sync_end", 20001, nProtoField::Marker, false, -1, 0, "" },
};
static nProtoField const s_Engine_VoteItem[] = {
    { "vote_id", 1, nProtoField::UInt32, false, -1, 0, "" },
    { "legacy_message_end_marker", 20000, nProtoField::Marker, false, -1, 0, "" },
};
static nProtoField const s_Engine_VoteItemHarm[] = {
    { "player_id", 1, nProtoField::UInt32, false, -1, 0, "" },
    { "base", 15, nProtoField::Message, false, 33, 0, "" },
    { "legacy_message_end_marker", 20000, nProtoField::Marker, false, -1, 0, "" },
};
static nProtoField const s_Engine_VoteItemServerControlledProperties[] = {
    { "description", 1, nProtoField::String, false, -1, 0, "" },
    { "details", 2, nProtoField::String, false, -1, 0, "" },
    { "legacy_message_end_marker", 20000, nProtoField::Marker, false, -1, 0, "" },
};
static nProtoField const s_Engine_VoteItemServerControlled[] = {
    { "properties", 1, nProtoField::Message, false, 35, 0, "" },
    { "base", 15, nProtoField::Message, false, 33, 0, "" },
    { "legacy_message_end_marker", 20000, nProtoField::Marker, false, -1, 0, "" },
};
static nProtoField const s_Engine_VoteChanges[] = {
    { "vote_id", 1, nProtoField::UInt32, false, -1, 0, "" },
    { "expired", 2, nProtoField::Bool, false, -1, 0, "" },
    { "properties", 3, nProtoField::Message, false, 35, 0, "" },
    { "legacy_message_end_marker", 20000, nProtoField::Marker, false, -1, 0, "" },
};
static nProtoField const s_Engine_LagNotification[] = {
    { "lag", 1, nProtoField::Float, false, -1, 0, "" },
    { "weight", 2, nProtoField::Float, false, -1, 0, "" },
    { "legacy_message_end_marker", 20000, nProtoField::Marker, false, -1, 0, "" },
};
static nProtoField const s_Tools_Position[] = {
    { "x", 1, nProtoField::Float, false, -1, 0, "" },
    { "y", 2, nProtoField::Float, false, -1, 0, "" },
    { "legacy_message_end_marker", 20000, nProtoField::Marker, false, -1, 0, "" },
};
static nProtoField const s_Tools_Direction[] = {
    { "x", 1, nProtoField::Float, false, -1, 0, "" },
    { "y", 2, nProtoField::Float, false, -1, 0, "" },
    { "legacy_message_end_marker", 20000, nProtoField::Marker, false, -1, 0, "" },
};
static nProtoField const s_Game_WallCoordSync[] = {
    { "dangerous", 1, nProtoField::Bool, false, -1, 0, "" },
    { "distance", 2, nProtoField::Float, false, -1, 0, "" },
    { "time", 3, nProtoField::Float, false, -1, 0, "" },
    { "legacy_create_end", 20000, nProtoField::Marker, false, -1, 0, "" },
};
static nProtoField const s_Game_PlayerWallSync[] = {
    { "base", 1, nProtoField::Message, false, 27, 0, "" },
    { "cycle_id", 2, nProtoField::UInt32, false, -1, 0, "" },
    { "begin_pos", 3, nProtoField::Message, false, 39, 0, "" },
    { "direction", 4, nProtoField::Message, false, 40, 0, "" },
    { "begin_distance", 5, nProtoField::Float, false, -1, 0, "" },
    { "begin_time", 6, nProtoField::Float, false, -1, 0, "" },
    { "preliminary", 7, nProtoField::Int32, false, -1, 0, "" },
    { "legacy_create_end", 20000, nProtoField::Marker, false, -1, 0, "" },
    { "end_pos", 8, nProtoField::Message, false, 39, 0, "" },
    { "end_time", 9, nProtoField::Float, false, -1, 0, "" },
    { "in_grid", 10, nProtoField::Bool, false, -1, 0, "" },
    { "segments", 11, nProtoField::Message, true, 41, 0, "" },
    { "legacy_sync_end", 20001, nProtoField::Marker, false, -1, 0, "" },
};
static nProtoField const s_Game_GameSync[] = {
    { "base", 1, nProtoField::Message, false, 27, 0, "" },
    { "legacy_create_end", 20000, nProtoField::Marker, false, -1, 0, "" },
    { "state", 2, nProtoField::UInt32, false, -1, 0, "" },
    { "legacy_sync_end", 20001, nProtoField::Marker, false, -1, 0, "" },
    { "matches", 3, nProtoField::SInt32, false, -1, 0, "" },
};
static nProtoField const s_Game_FullscreenMessage[] = {
    { "title", 1, nProtoField::String, false, -1, 0, "" },
    { "message", 2, nProtoField::String, false, -1, 0, "" },
    { "timeout", 3, nProtoField::Float, false, -1, 0, "" },
    { "legacy_message_end_marker", 20000, nProtoField::Marker, false, -1, 0, "" },
};
static nProtoField const s_Engine_NetGameObjectSync[] = {
    { "base", 1, nProtoField::Message, false, 27, 0, "" },
    { "player_id", 2, nProtoField::UInt32, false, -1, 0, "" },
    { "autodelete", 3, nProtoField::Bool, false, -1, 0, "" },
    { "legacy_create_end", 20000, nProtoField::Marker, false, -1, 0, "" },
    { "last_time", 4, nProtoField::Float, false, -1, 0, "" },
    { "direction", 5, nProtoField::Message, false, 40, 0, "" },
    { "position", 6, nProtoField::Message, false, 39, 0, "" },
    { "legacy_sync_end", 20001, nProtoField::Marker, false, -1, 0, "" },
};
static nProtoField const s_Game_CycleMovementSync[] = {
    { "base", 1, nProtoField::Message, false, 45, 0, "" },
    { "legacy_create_end", 20000, nProtoField::Marker, false, -1, 0, "" },
    { "legacy_sync_end", 20001, nProtoField::Marker, false, -1, 0, "" },
};
static nProtoField const s_Tools_Color[] = {
    { "r", 1, nProtoField::Float, false, -1, 0, "" },
    { "g", 2, nProtoField::Float, false, -1, 0, "" },
    { "b", 3, nProtoField::Float, false, -1, 0, "" },
    { "legacy_message_end_marker", 20000, nProtoField::Marker, false, -1, 0, "" },
    { "a", 4, nProtoField::Float, false, -1, 1, "" },
};
static nProtoField const s_Game_CycleSync[] = {
    { "base", 1, nProtoField::Message, false, 46, 0, "" },
    { "color", 16, nProtoField::Message, false, 47, 0, "" },
    { "legacy_create_end", 20000, nProtoField::Marker, false, -1, 0, "" },
    { "speed", 2, nProtoField::Float, false, -1, 0, "" },
    { "alive", 17, nProtoField::Bool, false, -1, 0, "" },
    { "distance", 3, nProtoField::Float, false, -1, 0, "" },
    { "wall_id", 4, nProtoField::UInt32, false, -1, 0, "" },
    { "turns", 5, nProtoField::UInt32, false, -1, 0, "" },
    { "braking", 6, nProtoField::Bool, false, -1, 0, "" },
    { "last_turn_position", 7, nProtoField::Message, false, 39, 0, "" },
    { "rubber_compressed", 8, nProtoField::UInt32, false, -1, 0, "" },
    { "rubber_effectiveness_compressed", 9, nProtoField::UInt32, false, -1, 0, "" },
    { "last_message_id", 10, nProtoField::UInt32, false, -1, 0, "" },
    { "brake_compressed", 11, nProtoField::UInt32, false, -1, 0, "" },
    { "legacy_sync_end", 20001, nProtoField::Marker, false, -1, 0, "" },
};
static nProtoField const s_Game_AIPlayerSync[] = {
    { "base", 1, nProtoField::Message, false, 29, 0, "" },
    { "legacy_create_end", 20000, nProtoField::Marker, false, -1, 0, "" },
    { "legacy_sync_end", 20001, nProtoField::Marker, false, -1, 0, "" },
};
static nProtoField const s_Game_AITeamSync[] = {
    { "base", 1, nProtoField::Message, false, 32, 0, "" },
    { "legacy_create_end", 20000, nProtoField::Marker, false, -1, 0, "" },
    { "legacy_sync_end", 20001, nProtoField::Marker, false, -1, 0, "" },
};
static nProtoField const s_Tools_Function[] = {
    { "id", 16, nProtoField::UInt32, false, -1, 1, "" },
    { "offset", 1, nProtoField::Float, false, -1, 0, "" },
    { "slope", 2, nProtoField::Float, false, -1, 0, "" },
    { "legacy_message_end_marker", 20000, nProtoField::Marker, false, -1, 0, "" },
};
static nProtoField const s_Game_ZoneV1Sync[] = {
    { "base", 1, nProtoField::Message, false, 45, 0, "" },
    { "create_time", 2, nProtoField::Float, false, -1, 0, "" },
    { "legacy_create_end", 20000, nProtoField::Marker, false, -1, 0, "" },
    { "color", 3, nProtoField::Message, false, 47, 0, "" },
    { "reference_time", 4, nProtoField::Float, false, -1, 0, "" },
    { "pos_x", 5, nProtoField::Message, false, 51, 0, "" },
    { "pos_y", 6, nProtoField::Message, false, 51, 0, "" },
    { "radius", 7, nProtoField::Message, false, 51, 0, "" },
    { "rotation_speed", 8, nProtoField::Message, false, 51, 0, "" },
    { "legacy_sync_end", 20001, nProtoField::Marker, false, -1, 0, "" },
};
static nProtoField const s_Tools_PolynomialSync[] = {
    { "reference", 1, nProtoField::Float, false, -1, 0, "" },
    { "coefficients", 2, nProtoField::Float, true, -1, 0, "" },
    { "legacy_sync_end", 20001, nProtoField::Marker, false, -1, 0, "" },
};
static nProtoField const s_Zone_ShapeSync[] = {
    { "base", 1, nProtoField::Message, false, 45, 0, "" },
    { "creation_time", 2, nProtoField::Float, false, -1, 0, "" },
    { "legacy_create_end", 20000, nProtoField::Marker, false, -1, 0, "" },
    { "reference_time", 4, nProtoField::Float, false, -1, 0, "" },
    { "pos_x", 5, nProtoField::Message, false, 51, 0, "" },
    { "pos_y", 6, nProtoField::Message, false, 51, 0, "" },
    { "scale", 7, nProtoField::Message, false, 51, 0, "" },
    { "rotation2", 8, nProtoField::Message, false, 53, 0, "" },
    { "color", 9, nProtoField::Message, false, 47, 0, "" },
    { "legacy_sync_end", 20001, nProtoField::Marker, false, -1, 0, "" },
    { "segments", 10, nProtoField::Message, false, 53, 0, "" },
    { "segment_length", 11, nProtoField::Message, false, 53, 0, "" },
    { "pos_z_bottom", 12, nProtoField::Message, false, 53, 0, "" },
    { "height", 13, nProtoField::Message, false, 53, 0, "" },
    { "segment_steps", 14, nProtoField::Message, false, 53, 0, "" },
    { "floor_scale_pct", 15, nProtoField::Message, false, 53, 0, "" },
    { "proximity_distance", 16, nProtoField::Message, false, 53, 0, "" },
    { "proximity_offset", 17, nProtoField::Message, false, 53, 0, "" },
};
static nProtoField const s_Zone_ShapeCircleSync[] = {
    { "base", 1, nProtoField::Message, false, 54, 0, "" },
    { "radius", 2, nProtoField::Message, false, 51, 0, "" },
};
static nProtoField const s_Zone_FunctionPointSync[] = {
    { "x", 1, nProtoField::Message, false, 51, 0, "" },
    { "y", 2, nProtoField::Message, false, 51, 0, "" },
};
static nProtoField const s_Zone_ShapePolygonSync[] = {
    { "base", 1, nProtoField::Message, false, 54, 0, "" },
    { "points", 2, nProtoField::Message, true, 56, 0, "" },
};

static nProtoType const s_types[] = {
    { "Network.Ack", s_Network_Ack, int( sizeof( s_Network_Ack ) / sizeof( s_Network_Ack[0] ) ) },
    { "Network.Connection", s_Network_Connection, int( sizeof( s_Network_Connection ) / sizeof( s_Network_Connection[0] ) ) },
    { "Network.LoginDenied", s_Network_LoginDenied, int( sizeof( s_Network_LoginDenied ) / sizeof( s_Network_LoginDenied[0] ) ) },
    { "Network.LoginIgnored", s_Network_LoginIgnored, int( sizeof( s_Network_LoginIgnored ) / sizeof( s_Network_LoginIgnored[0] ) ) },
    { "Network.VersionSync", s_Network_VersionSync, int( sizeof( s_Network_VersionSync ) / sizeof( s_Network_VersionSync[0] ) ) },
    { "Network.MD5Raw", s_Network_MD5Raw, int( sizeof( s_Network_MD5Raw ) / sizeof( s_Network_MD5Raw[0] ) ) },
    { "Network.Hash", s_Network_Hash, int( sizeof( s_Network_Hash ) / sizeof( s_Network_Hash[0] ) ) },
    { "Network.EncodingOptions", s_Network_EncodingOptions, int( sizeof( s_Network_EncodingOptions ) / sizeof( s_Network_EncodingOptions[0] ) ) },
    { "Network.LoginAccepted", s_Network_LoginAccepted, int( sizeof( s_Network_LoginAccepted ) / sizeof( s_Network_LoginAccepted[0] ) ) },
    { "Network.Logout", s_Network_Logout, int( sizeof( s_Network_Logout ) / sizeof( s_Network_Logout[0] ) ) },
    { "Network.ConsoleMessage", s_Network_ConsoleMessage, int( sizeof( s_Network_ConsoleMessage ) / sizeof( s_Network_ConsoleMessage[0] ) ) },
    { "Network.CenterMessage", s_Network_CenterMessage, int( sizeof( s_Network_CenterMessage ) / sizeof( s_Network_CenterMessage[0] ) ) },
    { "Network.VersionControl", s_Network_VersionControl, int( sizeof( s_Network_VersionControl ) / sizeof( s_Network_VersionControl[0] ) ) },
    { "Network.IDBlock", s_Network_IDBlock, int( sizeof( s_Network_IDBlock ) / sizeof( s_Network_IDBlock[0] ) ) },
    { "Network.GrantIDs", s_Network_GrantIDs, int( sizeof( s_Network_GrantIDs ) / sizeof( s_Network_GrantIDs[0] ) ) },
    { "Network.DestroyObjects", s_Network_DestroyObjects, int( sizeof( s_Network_DestroyObjects ) / sizeof( s_Network_DestroyObjects[0] ) ) },
    { "Network.ReadyObjects", s_Network_ReadyObjects, int( sizeof( s_Network_ReadyObjects ) / sizeof( s_Network_ReadyObjects[0] ) ) },
    { "Network.ClearObjects", s_Network_ClearObjects, int( sizeof( s_Network_ClearObjects ) / sizeof( s_Network_ClearObjects[0] ) ) },
    { "Network.SyncAck", s_Network_SyncAck, int( sizeof( s_Network_SyncAck ) / sizeof( s_Network_SyncAck[0] ) ) },
    { "Network.Sync", s_Network_Sync, int( sizeof( s_Network_Sync ) / sizeof( s_Network_Sync[0] ) ) },
    { "Network.PasswordRequest", s_Network_PasswordRequest, int( sizeof( s_Network_PasswordRequest ) / sizeof( s_Network_PasswordRequest[0] ) ) },
    { "Network.SmallServerInfoBase", s_Network_SmallServerInfoBase, int( sizeof( s_Network_SmallServerInfoBase ) / sizeof( s_Network_SmallServerInfoBase[0] ) ) },
    { "Network.SmallServerInfo", s_Network_SmallServerInfo, int( sizeof( s_Network_SmallServerInfo ) / sizeof( s_Network_SmallServerInfo[0] ) ) },
    { "Network.SettingsDigest", s_Network_SettingsDigest, int( sizeof( s_Network_SettingsDigest ) / sizeof( s_Network_SettingsDigest[0] ) ) },
    { "Network.BigServerInfo", s_Network_BigServerInfo, int( sizeof( s_Network_BigServerInfo ) / sizeof( s_Network_BigServerInfo[0] ) ) },
    { "Network.Config", s_Network_Config, int( sizeof( s_Network_Config ) / sizeof( s_Network_Config[0] ) ) },
    { "Engine.Chat", s_Engine_Chat, int( sizeof( s_Engine_Chat ) / sizeof( s_Engine_Chat[0] ) ) },
    { "Network.NetObjectSync", s_Network_NetObjectSync, int( sizeof( s_Network_NetObjectSync ) / sizeof( s_Network_NetObjectSync[0] ) ) },
    { "Tools.ShortColor", s_Tools_ShortColor, int( sizeof( s_Tools_ShortColor ) / sizeof( s_Tools_ShortColor[0] ) ) },
    { "Engine.PlayerNetIDSync", s_Engine_PlayerNetIDSync, int( sizeof( s_Engine_PlayerNetIDSync ) / sizeof( s_Engine_PlayerNetIDSync[0] ) ) },
    { "Engine.PlayerRemoved", s_Engine_PlayerRemoved, int( sizeof( s_Engine_PlayerRemoved ) / sizeof( s_Engine_PlayerRemoved[0] ) ) },
    { "Engine.TimerSync", s_Engine_TimerSync, int( sizeof( s_Engine_TimerSync ) / sizeof( s_Engine_TimerSync[0] ) ) },
    { "Engine.TeamSync", s_Engine_TeamSync, int( sizeof( s_Engine_TeamSync ) / sizeof( s_Engine_TeamSync[0] ) ) },
    { "Engine.VoteItem", s_Engine_VoteItem, int( sizeof( s_Engine_VoteItem ) / sizeof( s_Engine_VoteItem[0] ) ) },
    { "Engine.VoteItemHarm", s_Engine_VoteItemHarm, int( sizeof( s_Engine_VoteItemHarm ) / sizeof( s_Engine_VoteItemHarm[0] ) ) },
    { "Engine.VoteItemServerControlledProperties", s_Engine_VoteItemServerControlledProperties, int( sizeof( s_Engine_VoteItemServerControlledProperties ) / sizeof( s_Engine_VoteItemServerControlledProperties[0] ) ) },
    { "Engine.VoteItemServerControlled", s_Engine_VoteItemServerControlled, int( sizeof( s_Engine_VoteItemServerControlled ) / sizeof( s_Engine_VoteItemServerControlled[0] ) ) },
    { "Engine.VoteChanges", s_Engine_VoteChanges, int( sizeof( s_Engine_VoteChanges ) / sizeof( s_Engine_VoteChanges[0] ) ) },
    { "Engine.LagNotification", s_Engine_LagNotification, int( sizeof( s_Engine_LagNotification ) / sizeof( s_Engine_LagNotification[0] ) ) },
    { "Tools.Position", s_Tools_Position, int( sizeof( s_Tools_Position ) / sizeof( s_Tools_Position[0] ) ) },
    { "Tools.Direction", s_Tools_Direction, int( sizeof( s_Tools_Direction ) / sizeof( s_Tools_Direction[0] ) ) },
    { "Game.WallCoordSync", s_Game_WallCoordSync, int( sizeof( s_Game_WallCoordSync ) / sizeof( s_Game_WallCoordSync[0] ) ) },
    { "Game.PlayerWallSync", s_Game_PlayerWallSync, int( sizeof( s_Game_PlayerWallSync ) / sizeof( s_Game_PlayerWallSync[0] ) ) },
    { "Game.GameSync", s_Game_GameSync, int( sizeof( s_Game_GameSync ) / sizeof( s_Game_GameSync[0] ) ) },
    { "Game.FullscreenMessage", s_Game_FullscreenMessage, int( sizeof( s_Game_FullscreenMessage ) / sizeof( s_Game_FullscreenMessage[0] ) ) },
    { "Engine.NetGameObjectSync", s_Engine_NetGameObjectSync, int( sizeof( s_Engine_NetGameObjectSync ) / sizeof( s_Engine_NetGameObjectSync[0] ) ) },
    { "Game.CycleMovementSync", s_Game_CycleMovementSync, int( sizeof( s_Game_CycleMovementSync ) / sizeof( s_Game_CycleMovementSync[0] ) ) },
    { "Tools.Color", s_Tools_Color, int( sizeof( s_Tools_Color ) / sizeof( s_Tools_Color[0] ) ) },
    { "Game.CycleSync", s_Game_CycleSync, int( sizeof( s_Game_CycleSync ) / sizeof( s_Game_CycleSync[0] ) ) },
    { "Game.AIPlayerSync", s_Game_AIPlayerSync, int( sizeof( s_Game_AIPlayerSync ) / sizeof( s_Game_AIPlayerSync[0] ) ) },
    { "Game.AITeamSync", s_Game_AITeamSync, int( sizeof( s_Game_AITeamSync ) / sizeof( s_Game_AITeamSync[0] ) ) },
    { "Tools.Function", s_Tools_Function, int( sizeof( s_Tools_Function ) / sizeof( s_Tools_Function[0] ) ) },
    { "Game.ZoneV1Sync", s_Game_ZoneV1Sync, int( sizeof( s_Game_ZoneV1Sync ) / sizeof( s_Game_ZoneV1Sync[0] ) ) },
    { "Tools.PolynomialSync", s_Tools_PolynomialSync, int( sizeof( s_Tools_PolynomialSync ) / sizeof( s_Tools_PolynomialSync[0] ) ) },
    { "Zone.ShapeSync", s_Zone_ShapeSync, int( sizeof( s_Zone_ShapeSync ) / sizeof( s_Zone_ShapeSync[0] ) ) },
    { "Zone.ShapeCircleSync", s_Zone_ShapeCircleSync, int( sizeof( s_Zone_ShapeCircleSync ) / sizeof( s_Zone_ShapeCircleSync[0] ) ) },
    { "Zone.FunctionPointSync", s_Zone_FunctionPointSync, int( sizeof( s_Zone_FunctionPointSync ) / sizeof( s_Zone_FunctionPointSync[0] ) ) },
    { "Zone.ShapePolygonSync", s_Zone_ShapePolygonSync, int( sizeof( s_Zone_ShapePolygonSync ) / sizeof( s_Zone_ShapePolygonSync[0] ) ) },
};

static nProtoDescriptor const s_descriptors[] = {
    { 1, 0, nProtoDescriptor::Plain },   // Network.Ack
    { 3, 2, nProtoDescriptor::Plain },   // Network.LoginDenied
    { 4, 3, nProtoDescriptor::Plain },   // Network.LoginIgnored
    { 5, 8, nProtoDescriptor::Plain },   // Network.LoginAccepted
    { 7, 9, nProtoDescriptor::Plain },   // Network.Logout
    { 8, 10, nProtoDescriptor::Plain },   // Network.ConsoleMessage
    { 9, 11, nProtoDescriptor::Plain },   // Network.CenterMessage
    { 10, 12, nProtoDescriptor::Plain },   // Network.VersionControl
    { 20, 14, nProtoDescriptor::Plain },   // Network.GrantIDs
    { 22, 15, nProtoDescriptor::Plain },   // Network.DestroyObjects
    { 25, 16, nProtoDescriptor::Plain },   // Network.ReadyObjects
    { 26, 17, nProtoDescriptor::Plain },   // Network.ClearObjects
    { 27, 18, nProtoDescriptor::Plain },   // Network.SyncAck
    { 28, 19, nProtoDescriptor::Plain },   // Network.Sync
    { 40, 20, nProtoDescriptor::Plain },   // Network.PasswordRequest
    { 50, 22, nProtoDescriptor::Plain },   // Network.SmallServerInfo
    { 51, 24, nProtoDescriptor::Plain },   // Network.BigServerInfo
    { 60, 25, nProtoDescriptor::Config },   // Network.Config
    { 200, 26, nProtoDescriptor::Plain },   // Engine.Chat
    { 201, 29, nProtoDescriptor::Object },   // Engine.PlayerNetIDSync
    { 202, 30, nProtoDescriptor::Plain },   // Engine.PlayerRemoved
    { 203, 26, nProtoDescriptor::Plain },   // Engine.Chat
    { 210, 31, nProtoDescriptor::Object },   // Engine.TimerSync
    { 220, 32, nProtoDescriptor::Object },   // Engine.TeamSync
    { 231, 34, nProtoDescriptor::Plain },   // Engine.VoteItemHarm
    { 232, 36, nProtoDescriptor::Plain },   // Engine.VoteItemServerControlled
    { 233, 37, nProtoDescriptor::Plain },   // Engine.VoteChanges
    { 240, 38, nProtoDescriptor::Plain },   // Engine.LagNotification
    { 300, 42, nProtoDescriptor::Object },   // Game.PlayerWallSync
    { 310, 43, nProtoDescriptor::Object },   // Game.GameSync
    { 312, 44, nProtoDescriptor::Plain },   // Game.FullscreenMessage
    { 320, 48, nProtoDescriptor::Object },   // Game.CycleSync
    { 330, 49, nProtoDescriptor::Object },   // Game.AIPlayerSync
    { 331, 50, nProtoDescriptor::Object },   // Game.AITeamSync
    { 340, 52, nProtoDescriptor::Object },   // Game.ZoneV1Sync
    { 350, 55, nProtoDescriptor::Shape },   // Zone.ShapeCircleSync
    { 360, 57, nProtoDescriptor::Shape },   // Zone.ShapePolygonSync
};
