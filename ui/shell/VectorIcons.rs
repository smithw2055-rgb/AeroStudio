module AeroStudio.Shell;

import Aero.UI;
import Aero.UI.Workbench;
import Aero.Native;

public partial class StudioShell {
    public string VectorIconSvg(string name) {
        if (name == "move") { return "M12,2 L15,5 H13 V11 H19 V9 L22,12 L19,15 V13 H13 V19 H15 L12,22 L9,19 H11 V13 H5 V15 L2,12 L5,9 V11 H11 V5 H9 Z"; }
        if (name == "rotate") { return "M12,4 A8,8 0 1,1 5,15 H7 A6,6 0 1,0 12,6 V9 L8,5.5 L12,2 Z"; }
        if (name == "scale") { return "M3,3 H10 V5 H6.4 L11.7,10.3 L10.3,11.7 L5,6.4 V10 H3 Z M14,14 H21 V21 H14 Z"; }
        if (name == "snap") { return "M6,2 H10 V6 H6 Z M14,2 H18 V6 H14 Z M6,7 H10 V12 A2,2 0 0,0 14,12 V7 H18 V12 A6,6 0 0,1 6,12 Z M11,19 L13,22 L9,22 Z"; }
        if (name == "undo") { return "M9,7 L4,12 L9,17 V14 H16 A4,4 0 0,1 20,18 H22 A6,6 0 0,0 16,12 H9 Z"; }
        if (name == "redo") { return "M15,7 L20,12 L15,17 V14 H8 A4,4 0 0,0 4,18 H2 A6,6 0 0,1 8,12 H15 Z"; }
        if (name == "save") { return "M4,3 H17 L20,6 V20 H4 Z M7,5 V9 H15 V5 Z M7,13 V18 H17 V13 Z"; }
        if (name == "play") { return "M7,4 L19,12 L7,20 Z"; }
        if (name == "pause") { return "M6,4 H10 V20 H6 Z M14,4 H18 V20 H14 Z"; }
        if (name == "step") { return "M5,4 L14,12 L5,20 Z M16,4 H19 V20 H16 Z"; }
        if (name == "stop") { return "M5,5 H19 V19 H5 Z"; }
        if (name == "keep") { return "M5,5 H15 V15 H5 Z M17,8 L21,12 L17,16 Z"; }
        if (name == "cube") { return "M12,2 L21,7 V17 L12,22 L3,17 V7 Z M12,4.3 L5.2,8.1 L12,11.9 L18.8,8.1 Z"; }
        if (name == "tearoff") { return "M4,6 H14 V16 H4 Z M10,2 H20 V12 H18 V4 H10 Z"; }
        if (name == "export") { return "M12,3 L17,8 H14 V15 H10 V8 H7 Z M4,17 H20 V20 H4 Z"; }
        if (name == "eye") { return "M2,12 C5,7 9,5 12,5 C15,5 19,7 22,12 C19,17 15,19 12,19 C9,19 5,17 2,12 Z M12,9 A3,3 0 1,0 12,15 A3,3 0 1,0 12,9 Z"; }
        if (name == "eye_off") { return "M3,4 L20,21 L18.5,22 L15,18.5 C14,18.8 13,19 12,19 C8.5,19 5,17 2,12 C3.5,9.5 5.3,7.7 7.3,6.6 L2,5 Z M12,5 C15.5,5 19,7 22,12 C21,13.7 19.7,15.2 18.3,16.3 L16.7,14.7 C17.7,13.9 18.6,13 19.4,12 C17,8.7 14.3,7 12,7 C11.1,7 10.2,7.2 9.3,7.6 L7.8,6.1 C9.1,5.4 10.5,5 12,5 Z"; }
        if (name == "lock") { return "M7,10 V7 A5,5 0 0,1 17,7 V10 H19 V21 H5 V10 Z M9,10 H15 V7 A3,3 0 0,0 9,7 Z"; }
        if (name == "unlock") { return "M7,10 V7 A5,5 0 0,1 16,4.5 L14.5,6 A3,3 0 0,0 9,7 V10 H19 V21 H5 V10 Z"; }
        if (name == "folder") { return "M2,5 H9 L11,7 H22 V19 H2 Z"; }
        if (name == "camera") { return "M3,7 H15 V17 H3 Z M15,10 L21,7 V17 L15,14 Z"; }
        if (name == "light") { return "M12,3 L14,7 H10 Z M12,17 L14,21 H10 Z M3,12 L7,10 V14 Z M17,10 L21,12 L17,14 Z M12,8 A4,4 0 1,0 12,16 A4,4 0 1,0 12,8 Z"; }
        if (name == "sprite") { return "M3,4 H21 V20 H3 Z M6,16 L10,11 L13,14 L16,10 L19,16 Z"; }
        if (name == "anim_root") { return "M3,4 H21 V20 H3 Z M5.5,6.5 V17.5 H18.5 V6.5 Z M8,9.5 H16 V14.5 H8 Z"; }
        if (name == "anim_group") { return "M3,7 H16 V20 H3 Z M5,9 V18 H14 V9 Z M7.5,11.2 L12.5,13.5 L7.5,15.8 Z M7,3 H20 V16 H18 V5 H7 Z"; }
        if (name == "anim_clip") { return "M3,4 H21 V20 H3 Z M5,6 V8 H7 V6 Z M9,6 V8 H15 V6 Z M17,6 V8 H19 V6 Z M5,16 V18 H7 V16 Z M9,16 V18 H15 V16 Z M17,16 V18 H19 V16 Z M9.5,9.5 L16,12 L9.5,14.5 Z"; }
        if (name == "anim_sprite") { return "M3,4 H21 V20 H3 Z M5,6 V8 H7 V6 Z M9,6 V8 H15 V6 Z M17,6 V8 H19 V6 Z M5,16 V18 H7 V16 Z M9,16 V18 H15 V16 Z M17,16 V18 H19 V16 Z M6.5,14.5 L10,10.5 L12.8,13 L15.2,10.5 L17.5,14.5 Z"; }
        if (name == "anim_player") { return "M4,4 H20 V20 H4 Z M6,6 V8 H18 V6 Z M9,10.5 L16,14 L9,17.5 Z"; }
        if (name == "tilemap") { return "M3,3 H11 V11 H3 Z M13,3 H21 V11 H13 Z M3,13 H11 V21 H3 Z M13,13 H21 V21 H13 Z"; }
        if (name == "collider") { return "M4,4 H20 V20 H4 Z M7,7 V17 H17 V7 Z"; }
        if (name == "script_scroll") { return "M7,3 H19 Q22,3 22,6 V8 H19 V17 Q19,21 15.5,21 H5 Q2,21 2,18 V15 H5 V6 Q5,3 7,3 Z M8,5 Q7,5 7,6 V15 H14 V18 Q14,19 15.5,19 Q17,19 17,17 V5 Z M4,17 V18 Q4,19 5,19 H12.2 L12,17 Z M19,5 V6 H20 Q20,5 19,5 Z M9,7 H15 V8.5 H9 Z M9,10.5 H15 V12 H9 Z"; }
        if (name == "script") { return "M9,6 L3,12 L9,18 L10.5,16.5 L6,12 L10.5,7.5 Z M15,6 L21,12 L15,18 L13.5,16.5 L18,12 L13.5,7.5 Z"; }
        if (name == "prefab") { return "M12,2 L20,6.5 V17.5 L12,22 L4,17.5 V6.5 Z M12,6 L8,8.5 V15.5 L12,18 L16,15.5 V8.5 Z"; }
        if (name == "material") { return "M12,2 A10,10 0 1,0 12,22 A10,10 0 1,0 12,2 Z M12,5 A7,7 0 0,1 19,12 H12 Z"; }
        if (name == "graph") { return "M3,3 H10 V10 H3 Z M5,5 V8 H8 V5 Z M14,14 H21 V21 H14 Z M16,16 V19 H19 V16 Z M10,5.6 H18.4 V14 H16.6 V7.4 H10 Z"; }
        if (name == "seq") { return "M4,6 H20 V8 H4 Z M4,11 H16 V13 H4 Z M4,16 H18 V18 H4 Z"; }
        if (name == "audio") { return "M11,5 L6,9 H2 V15 H6 L11,19 Z M14.5,8.2 A4.8,4.8 0 0,1 14.5,15.8 L13.3,14.5 A3.1,3.1 0 0,0 13.3,9.5 Z M17.2,5.3 A8.8,8.8 0 0,1 17.2,18.7 L15.9,17.4 A7.0,7.0 0 0,0 15.9,6.6 Z"; }
        if (name == "close") { return "M6,6 L18,18 M18,6 L6,18"; }
        if (name == "add") { return "M11,4 H13 V11 H20 V13 H13 V20 H11 V13 H4 V11 H11 Z"; }
        if (name == "remove" || name == "minus") { return "M0,0 H0.01 V0.01 Z M24,24 H23.99 V23.99 Z M5,11 H19 V13 H5 Z"; }
        if (name == "scene") { return "M3,4 H21 V16 H3 Z M5,6 V14 H19 V6 Z M11,16 H13 V18 H11 Z M7,18 H17 V20 H7 Z"; }
        if (name == "history") { return "M12,4 A8,8 0 1,1 5,15 H7 A6,6 0 1,0 12,6 V9 L8,5.5 L12,2 Z M11,8 H13 V13 L16,15 L15,16.5 L11,14 Z"; }
        if (name == "validator") { return "M12,2 L21,6 V12 C21,17 17,20.5 12,22 C7,20.5 3,17 3,12 V6 Z M10,13.5 L7.5,11 L6,12.5 L10,16.5 L18,8.5 L16.5,7 Z"; }
        if (name == "mute") { return "M11,5 L6,9 H2 V15 H6 L11,19 Z M15.2,8.5 L17.5,10.8 L19.8,8.5 L21.2,9.9 L18.9,12.2 L21.2,14.5 L19.8,15.9 L17.5,13.6 L15.2,15.9 L13.8,14.5 L16.1,12.2 L13.8,9.9 Z"; }
        if (name == "stats") { return "M4,18 H20 V20 H4 Z M5,12 H8 V17 H5 Z M10,8 H13 V17 H10 Z M15,5 H18 V17 H15 Z"; }
        if (name == "maximize") { return "M4,4 H10 V6 H6 V10 H4 Z M14,4 H20 V10 H18 V6 H14 Z M4,14 H6 V18 H10 V20 H4 Z M18,14 H20 V20 H14 V18 H18 Z"; }
        if (name == "brush") { return "M18,3 L21,6 L10,17 L7,14 Z M7,14 C5,14 4,16 4,18 C3,19 2,20 2,20 C4,20 7,20 8,18 C9,17 9,16 8,15 Z"; }
        if (name == "eraser") { return "M15.5,3.5 L20.5,8.5 L11.5,17.5 H5.5 L2.5,14.5 Z M8.5,11.5 L5.2,14.8 L6.4,16 H10.6 L13.5,13.1 Z M11,19 H21 V21 H11 Z"; }
        if (name == "rect_fill") { return "M4,4 H20 V20 H4 Z M7,7 V17 H17 V7 Z"; }
        if (name == "flood_fill") { return "M5,11 L12,4 L18,10 L11,17 Z M19,14 C20.5,16 21,17.5 21,19 A2,2 0 0,1 17,19 C17,17.5 17.5,16 19,14 Z"; }
        if (name == "eyedropper") { return "M16,3 L21,8 L18,11 L16,9 L9,16 L6,18 L4,20 L3,19 L5,17 L7,14 L14,7 L12,5 Z"; }
        if (name == "layers") { return "M12,2.5 L21,7.5 L12,12.5 L3,7.5 Z M4.8,11.2 L12,15.2 L19.2,11.2 L21,12.2 L12,17.2 L3,12.2 Z M4.8,15.2 L12,19.2 L19.2,15.2 L21,16.2 L12,21.2 L3,16.2 Z"; }
        if (name == "copy") { return "M8,8 H19 V20 H8 Z M5,4 H15 V6 H7 V16 H5 Z"; }
        if (name == "paste") { return "M9,3 H15 V6 H19 V21 H5 V6 H9 Z M11,4 V5 H13 V4 Z"; }
        if (name == "zoom_fit") { return "M4,4 H9 V6 H6 V9 H4 Z M15,4 H20 V9 H18 V6 H15 Z M4,15 H6 V18 H9 V20 H4 Z M18,15 H20 V20 H15 V18 H18 Z M8,8 H16 V16 H8 Z"; }
        if (name == "bezier") { return "M3.6,17 C3.8,9.8 8.2,5.6 12,5.6 C15.8,5.6 20.2,9.8 20.4,17 H18.6 C18.4,10.9 14.8,7.4 12,7.4 C9.2,7.4 5.6,10.9 5.4,17 Z M2.5,16.5 H6.5 V20.5 H2.5 Z M17.5,16.5 H21.5 V20.5 H17.5 Z M10,4 H14 V8 H10 Z"; }
        if (name == "align_snap") { return "M3,3 H5 V21 H3 Z M7,6 H16 V10 H7 Z M7,14 H20 V18 H7 Z"; }
        if (name == "plugin") { return "M14.5,2 L17.5,5 L15,7.5 L17,9.5 L19.5,7 L22,9.5 L17,14.5 L15.5,13 L13,15.5 L14.5,17 L9.5,22 L7,19.5 L9.5,17 L7.5,15 L5,17.5 L2,14.5 L7,9.5 L8.5,11 L11,8.5 L9.5,7 Z"; }
        // Outliner & Entity
        if (name == "cube_add") { return "M0,0 H0.01 V0.01 Z M24,24 H23.99 V23.99 Z M10,3 L17,7 V15 L10,19 L3,15 V7 Z M10,5.2 L5,8.0 L10,10.8 L15,8.0 Z M18,14 H20 V17 H23 V19 H20 V22 H18 V19 H15 V17 H18 Z"; }
        if (name == "sprite_add") { return "M0,0 H0.01 V0.01 Z M24,24 H23.99 V23.99 Z M2,4 H17 V17 H2 Z M4.5,14 H15 L12.5,9.5 L10,12.5 L7.5,10 Z M18,14 H20 V17 H23 V19 H20 V22 H18 V19 H15 V17 H18 Z"; }
        if (name == "duplicate") { return "M8,8 H19 V20 H8 Z M4,4 H15 V6 H6 V16 H4 Z"; }
        if (name == "trash" || name == "delete") { return "M6,7 H18 V20 A1,1 0 0,1 17,21 H7 A1,1 0 0,1 6,20 Z M4,4 H9 L10,2.5 H14 L15,4 H20 V6 H4 Z M9,9 V18 H11 V9 Z M13,9 V18 H15 V9 Z"; }
        if (name == "reparent") { return "M3,3 H10 V8 H3 Z M14,3 H21 V8 H14 Z M8.5,16 H15.5 V21 H8.5 Z M5.6,8 H7.4 V11.2 H16.6 V8 H18.4 V13 H12.9 V16 H11.1 V13 H5.6 Z"; }
        // Viewport
        if (name == "grid") { return "M3,3 H21 V5 H3 Z M3,11 H21 V13 H3 Z M3,19 H21 V21 H3 Z M3,3 H5 V21 H3 Z M11,3 H13 V21 H11 Z M19,3 H21 V21 H19 Z"; }
        if (name == "collider_2d") { return "M3,3 H8 V5 H5 V8 H3 Z M16,3 H21 V8 H19 V5 H16 Z M3,16 H5 V19 H8 V21 H3 Z M19,16 H21 V21 H16 V19 H19 Z M8,8 H16 V16 H8 Z"; }
        if (name == "world") { return "M12,2 A10,10 0 1,0 12,22 A10,10 0 1,0 12,2 Z M12,4 A8,8 0 0,1 12,20 A8,8 0 0,1 12,4 Z M4,11 H20 V13 H4 Z M11,4 H13 V20 H11 Z"; }
        if (name == "local") { return "M12,3 L20,7.5 V16.5 L12,21 L4,16.5 V7.5 Z M12,5.3 L6.2,8.5 L12,11.7 L17.8,8.5 Z M11,12 H13 V19 H11 Z"; }
        if (name == "pivot") { return "M12,2 V7 H10 V2 Z M12,17 V22 H10 V17 Z M2,11 H7 V13 H2 Z M17,11 H22 V13 H17 Z M12,9 A3,3 0 1,0 12,15 A3,3 0 1,0 12,9 Z"; }
        if (name == "compass") { return "M12,2 A10,10 0 1,0 12,22 A10,10 0 1,0 12,2 Z M12,4.2 A7.8,7.8 0 1,1 12,19.8 A7.8,7.8 0 1,1 12,4.2 Z M16.2,7.8 L13.8,13.8 L7.8,16.2 L10.2,10.2 Z"; }
        if (name == "center") { return "M4,4 H20 V6 H4 Z M4,18 H20 V20 H4 Z M4,4 H6 V20 H4 Z M18,4 H20 V20 H18 Z M12,9 A3,3 0 1,0 12,15 A3,3 0 1,0 12,9 Z"; }
        if (name == "surface_snap") { return "M6,3 H9 V10 A3,3 0 0,0 15,10 V3 H18 V10 A6,6 0 0,1 6,10 Z M3,18 H21 V21 H3 Z"; }
        if (name == "shading") { return "M12,2 A10,10 0 1,0 12,22 A10,10 0 1,0 12,2 Z M12,4 V20 A8,8 0 0,0 12,4 Z"; }
        if (name == "speed") { return "M4,5 L12,12 L4,19 Z M12,5 L20,12 L12,19 Z"; }
        if (name == "keyboard") { return "M2,6 H22 V18 H2 Z M4,9 H7 V11 H4 Z M9,9 H12 V11 H9 Z M14,9 H17 V11 H14 Z M19,9 H20 V11 H19 Z M6,13 H18 V15 H6 Z"; }
        // Console / Diagnostics / SafetyNet
        if (name == "info") { return "M12,2 A10,10 0 1,0 12,22 A10,10 0 1,0 12,2 Z M11,7 H13 V9 H11 Z M11,11 H13 V17 H11 Z"; }
        if (name == "warning") { return "M12,3 L22,20 H2 Z M11,9 H13 V14 H11 Z M11,16 H13 V18 H11 Z"; }
        if (name == "error") { return "M12,2 A10,10 0 1,0 12,22 A10,10 0 1,0 12,2 Z M8.5,7 L12,10.5 L15.5,7 L17,8.5 L13.5,12 L17,15.5 L15.5,17 L12,13.5 L8.5,17 L7,15.5 L10.5,12 L7,8.5 Z"; }
        if (name == "collapse") { return "M4,5 H20 V7 H4 Z M4,17 H20 V19 H4 Z M12,8 L16,12 H13.5 V15 H10.5 V12 H8 Z"; }
        if (name == "search_scan") { return "M10,3 A7,7 0 1,0 10,17 A7,7 0 1,0 10,3 Z M10,5.5 A4.5,4.5 0 1,1 10,14.5 A4.5,4.5 0 1,1 10,5.5 Z M15.5,14 L21,19.5 L19.5,21 L14,15.5 Z"; }
        if (name == "wrench") { return "M19.5,6.5 L16.5,9.5 L14.5,7.5 L17.5,4.5 A5,5 0 0,0 11.5,11.5 L4,19 L5.5,20.5 L13,13 A5,5 0 0,0 19.5,6.5 Z"; }
        if (name == "refresh") { return "M12,4 A8,8 0 1,0 19.5,14.5 H17.3 A6,6 0 1,1 12,6 V9 L16.5,5.5 L12,2 Z"; }
        // Inspector / Prefab
        if (name == "spark_slice") { return "M3,4 H12 V6 H5 V13 H3 Z M3,15 H5 V19 H9 V21 H3 Z M14,3 L16,10 L23,12 L16,14 L14,21 L12,14 L5,12 L12,10 Z"; }
        if (name == "shape_none") { return "M12,2 A10,10 0 1,0 12,22 A10,10 0 1,0 12,2 Z M12,4 A8,8 0 1,1 12,20 A8,8 0 1,1 12,4 Z M5.6,7 L7,5.6 L18.4,17 L17,18.4 Z"; }
        if (name == "slope_left") { return "M4,5 L20,19 H4 Z"; }
        if (name == "slope_right") { return "M20,5 V19 H4 Z"; }
        if (name == "liquid") { return "M12,2 C15,7 19,11 19,15 A7,7 0 0,1 5,15 C5,11 9,7 12,2 Z M8,15 A4,4 0 0,0 12,19 V17 A2,2 0 0,1 10,15 Z"; }
        if (name == "apply") { return "M12,2 A10,10 0 1,0 12,22 A10,10 0 1,0 12,2 Z M10,14.5 L6.5,11 L8,9.5 L10,11.5 L16,5.5 L17.5,7 Z"; }
        if (name == "reset") { return "M12,5 A7,7 0 1,1 5.5,14.5 H7.7 A5,5 0 1,0 12,7 V10 L7.5,6.5 L12,3 Z"; }
        if (name == "open_external") { return "M4,4 H12 V6 H6 V18 H18 V12 H20 V20 H4 Z M14,4 H20 V10 H18 V7.4 L11.7,13.7 L10.3,12.3 L16.6,6 H14 Z"; }
        // Assets
        if (name == "folder_add") { return "M0,0 H0.01 V0.01 Z M24,24 H23.99 V23.99 Z M2,5 H9 L11,7 H22 V19 H2 Z M11,10 V13 H8 V15 H11 V18 H13 V15 H16 V13 H13 V10 Z"; }
        if (name == "scene_add") { return "M0,0 H0.01 V0.01 Z M24,24 H23.99 V23.99 Z M3,4 H17 V15 H3 Z M5,6 V13 H15 V6 Z M7,17 H13 V19 H7 Z M18,13 H20 V16 H23 V18 H20 V21 H18 V18 H15 V16 H18 Z"; }
        if (name == "material_add") { return "M0,0 H0.01 V0.01 Z M24,24 H23.99 V23.99 Z M10,3 A7,7 0 1,0 10,17 A7,7 0 1,0 10,3 Z M10,5.5 A4.5,4.5 0 0,1 14.5,10 H10 Z M18,14 H20 V17 H23 V19 H20 V22 H18 V19 H15 V17 H18 Z"; }
        if (name == "seq_add") { return "M0,0 H0.01 V0.01 Z M24,24 H23.99 V23.99 Z M3,5 H16 V7 H3 Z M3,10 H13 V12 H3 Z M3,15 H14 V17 H3 Z M18,13 H20 V16 H23 V18 H20 V21 H18 V18 H15 V16 H18 Z"; }
        if (name == "script_add") { return "M0,0 H0.01 V0.01 Z M24,24 H23.99 V23.99 Z M8,5 L3,10 L8,15 L9.4,13.6 L5.8,10 L9.4,6.4 Z M13,5 L18,10 L13,15 L11.6,13.6 L15.2,10 L11.6,6.4 Z M18,14 H20 V17 H23 V19 H20 V22 H18 V19 H15 V17 H18 Z"; }
        if (name == "exit_iso") { return "M10,4 L4,10 L10,16 V12 H18 V18 H20 V10 H10 Z"; }
        // Debugger & Profiler
        if (name == "continue") { return "M5,4 H8 V20 H5 Z M11,4 L20,12 L11,20 Z"; }
        if (name == "step_over") { return "M12,16 A2.5,2.5 0 1,0 12,21 A2.5,2.5 0 1,0 12,16 Z M4,13 A8,8 0 0,1 19,9.5 L21,7 V14 H14 L17,11.5 A6,6 0 0,0 6,13 Z"; }
        if (name == "step_into") { return "M12,17 A2.5,2.5 0 1,0 12,22 A2.5,2.5 0 1,0 12,17 Z M11,3 H13 V11 H16.5 L12,15.5 L7.5,11 H11 Z"; }
        if (name == "step_out") { return "M12,17 A2.5,2.5 0 1,0 12,22 A2.5,2.5 0 1,0 12,17 Z M11,15 H13 V7 H16.5 L12,2.5 L7.5,7 H11 Z"; }
        if (name == "dap") { return "M7,4 H9 V8 H15 V4 H17 V8 H19 V12 A7,7 0 0,1 13,18.9 V22 H11 V18.9 A7,7 0 0,1 5,12 V8 H7 Z"; }
        if (name == "eval") { return "M13,2 L5,13 H11 L9,22 L19,10 H13 Z"; }
        if (name == "capture") { return "M4,7 H8 L10,4 H14 L16,7 H20 V19 H4 Z M12,9 A4,4 0 1,0 12,17 A4,4 0 1,0 12,9 Z"; }
        if (name == "rewind") { return "M11,5 L3,12 L11,19 Z M20,5 L12,12 L20,19 Z"; }
        if (name == "latest") { return "M4,5 L13,12 L4,19 Z M12,5 L19,12 L12,19 Z M19,5 H21 V19 H19 Z"; }
        if (name == "baseline") { return "M6,3 H8 V21 H6 Z M8,4 H19 L16.5,8.5 L19,13 H8 Z"; }
        if (name == "diff") { return "M4,8 H16 V5 L21,9.5 L16,14 V11 H4 Z M20,16 H8 V19 L3,14.5 L8,10 V13 H20 Z"; }
        // Sequencer / Graph / Code / XAML
        if (name == "keyframe") { return "M12,3 L21,12 L12,21 L3,12 Z"; }
        if (name == "autokey") { return "M12,3 A9,9 0 1,0 12,21 A9,9 0 1,0 12,3 Z M12,5.5 A6.5,6.5 0 1,1 12,18.5 A6.5,6.5 0 1,1 12,5.5 Z M12,8 A4,4 0 1,0 12,16 A4,4 0 1,0 12,8 Z"; }
        if (name == "event_flag") { return "M5,3 H7 V21 H5 Z M7,4 H19 L16,8 L19,12 H7 Z"; }
        if (name == "node_add") { return "M0,0 H0.01 V0.01 Z M24,24 H23.99 V23.99 Z M3,4 H15 V14 H3 Z M18,14 H20 V17 H23 V19 H20 V22 H18 V19 H15 V17 H18 Z"; }
        if (name == "connect") { return "M3,7 H9 V13 H3 Z M15,11 H21 V17 H15 Z M9,9.5 H13 V14.5 H15 V12.5 H11 V11.5 H9 Z"; }
        if (name == "compile") { return "M5,4 H16 L20,8 V20 H5 Z M8,6 V10 H15 V6 Z M10,12 L16,15.5 L10,19 Z"; }
        if (name == "complete") { return "M7,4 L3,9 L7,14 L8.5,12.5 L5.5,9 L8.5,5.5 Z M17,4 L21,9 L17,14 L15.5,12.5 L18.5,9 L15.5,5.5 Z M11,14 H13 V20 H11 Z"; }
        if (name == "format") { return "M4,5 H20 V7 H4 Z M4,10 H14 V12 H4 Z M4,15 H18 V17 H4 Z M4,20 H12 V22 H4 Z"; }
        if (name == "widget_btn") { return "M3,7 H21 V17 H3 Z M6,10 H18 V14 H6 Z"; }
        if (name == "widget_text") { return "M4,5 H20 V8 H13.5 V19 H10.5 V8 H4 Z"; }
        if (name == "widget_stack") { return "M4,4 H20 V8 H4 Z M4,10 H20 V14 H4 Z M4,16 H20 V20 H4 Z"; }
        if (name == "widget_slider") { return "M3,11 H21 V13 H3 Z M11,7 H15 V17 H11 Z"; }
        if (name == "widget_check") { return "M4,4 H20 V20 H4 Z M9.5,14.5 L6.5,11.5 L8,10 L9.5,11.5 L15.5,5.5 L17,7 Z"; }
        if (name == "xaml") { return "M3,4 H21 V20 H3 Z M5,7 H19 V10 H5 Z M5,12 H11 V18 H5 Z M13,12 H19 V18 H13 Z"; }
        if (name == "file") { return "M5,2 H14 L19,7 V22 H5 Z M7,4 V20 H17 V8.5 H12.5 V4 Z"; }
        // Blend XAML Designer L-Toolbar & Alignment Icons (optically centered in 24x24 viewBox)
        if (name == "cursor_select") { return "M5.5,3 L5.5,19 L9.8,14.8 L12.8,21 L15,19.9 L12,13.8 H17.5 Z"; }
        if (name == "cursor_direct") { return "M6,3 L19,11.5 L12.5,13 L15.5,19.5 L13.3,20.5 L10.3,14 L6,18.5 Z"; }
        if (name == "hand_pan") { return "M9,3 H11 V10 H12 V2 H14 V10 H15 V4 H17 V11 H18 V7 H20 V15 A6,6 0 0,1 14,21 H10 A6,6 0 0,1 4,15 V10 H6 V13 H7 V5 H9 Z"; }
        if (name == "style_dropper") { return "M14,3 L21,10 L12,19 L5,12 Z M4,19 A2,2 0 1,0 8,19 C8,17.5 6,15.5 6,15.5 C6,15.5 4,17.5 4,19 Z"; }
        if (name == "pen_path") { return "M12,2 L19,14 L14,19 H10 L5,14 Z M11,9 A1.5,1.5 0 1,0 13,9 A1.5,1.5 0 1,0 11,9 Z M4,20 H20 V22 H4 Z"; }
        if (name == "shape_rect") { return "M3,5 H21 V19 H3 Z M5,7 V17 H19 V7 Z"; }
        if (name == "layout_grid") { return "M3,3 H21 V21 H3 Z M5,5 V11 H11 V5 Z M13,5 V11 H19 V5 Z M5,13 V19 H11 V13 Z M13,13 V19 H19 V13 Z"; }
        if (name == "media_img") { return "M3,4 H21 V20 H3 Z M5,6 V18 H19 V6 Z M8,9 A1.8,1.8 0 1,0 8,12.6 A1.8,1.8 0 1,0 8,9 Z M6,17 L11,12 L14,15 L16.5,12.5 L19,17 Z"; }
        if (name == "align_left") { return "M4,3 H6 V21 H4 Z M8,6 H19 V10 H8 Z M8,14 H15 V18 H8 Z"; }
        if (name == "align_center_h") { return "M11,2 H13 V5 H19 V9 H13 V13 H17 V17 H13 V22 H11 V17 H7 V13 H11 V9 H5 V5 H11 Z"; }
        if (name == "align_right") { return "M18,3 H20 V21 H18 Z M5,6 H16 V10 H5 Z M9,14 H16 V18 H9 Z"; }
        if (name == "align_top") { return "M3,4 H21 V6 H3 Z M6,8 H10 V19 H6 Z M14,8 H18 V15 H14 Z"; }
        if (name == "align_center_v") { return "M2,11 H5 V5 H9 V11 H13 V7 H17 V11 H22 V13 H17 V17 H13 V13 H9 V19 H5 V13 H2 Z"; }
        if (name == "align_bottom") { return "M3,18 H21 V20 H3 Z M6,5 H10 V16 H6 Z M14,9 H18 V16 H14 Z"; }
        if (name == "dist_h") { return "M3,3 H5 V21 H3 Z M19,3 H21 V21 H19 Z M10,6 H14 V18 H10 Z"; }
        if (name == "dist_v") { return "M3,3 H21 V5 H3 Z M3,19 H21 V21 H3 Z M6,10 H18 V14 H6 Z"; }
        if (name == "split_ui") { return "M3,4 H21 V20 H3 Z M5,6 V18 H19 V6 Z"; }
        if (name == "split_v") { return "M3,4 H21 V20 H3 Z M5,6 V18 H11 V6 Z M13,6 V18 H19 V6 Z"; }
        if (name == "split_h") { return "M3,4 H21 V20 H3 Z M5,6 V11 H19 V6 Z M5,13 V18 H19 V13 Z"; }
        if (name == "split_code") { return "M3,4 H21 V20 H3 Z M9.5,8 L5.5,12 L9.5,16 L10.8,14.7 L8.1,12 L10.8,9.3 Z M14.5,8 L18.5,12 L14.5,16 L13.2,14.7 L15.9,12 L13.2,9.3 Z"; }
        if (name == "swap_panes") { return "M4,7 H16 V4 L21,8.5 L16,13 V10 H4 Z M20,17 H8 V20 L3,15.5 L8,11 V14 H20 Z"; }
        if (name == "backdrop_3d") { return "M12,2 L21,7 V17 L12,22 L3,17 V7 Z M12,4.5 L5.5,8 L12,11.5 L18.5,8 Z M11,13 V19.5 L5,16 V9.8 Z"; }
        if (name == "chain_lock") { return "M8,7 H11 V9 H8 A3,3 0 0,0 8,15 H11 V17 H8 A5,5 0 0,1 8,7 Z M13,7 H16 A5,5 0 0,1 16,17 H13 V15 H16 A3,3 0 0,0 16,9 H13 Z M9,11 H15 V13 H9 Z"; }
        if (name == "arrow_up") { return "M12,4 L18,10 L16.6,11.4 L13,7.8 V20 H11 V7.8 L7.4,11.4 L6,10 Z"; }
        if (name == "arrow_down") { return "M11,4 H13 V16.2 L16.6,12.6 L18,14 L12,20 L6,14 L7.4,12.6 L11,16.2 Z"; }
        if (name == "unwrap") { return "M4,4 H10 V6 H6 V10 H4 Z M14,4 H20 V10 H18 V6 H14 Z M4,14 H6 V18 H10 V20 H4 Z M18,14 H20 V20 H14 V18 H18 Z M9,12 L12,9 L15,12 H13 V15 H11 V12 Z"; }
        if (name == "checkerboard") { return "M3,3 H21 V21 H3 Z M5,5 V9 H9 V5 Z M13,5 V9 H17 V5 Z M9,9 V13 H13 V9 Z M17,9 V13 H19 V9 Z M5,13 V17 H9 V13 Z M13,13 V17 H17 V13 Z M9,17 V19 H13 V17 Z"; }
        if (name == "ruler") { return "M3,6 H21 V18 H3 Z M5,8 V16 H19 V8 H17 V12 H15 V8 H13 V11 H11 V8 H9 V12 H7 V8 Z"; }
        if (name == "loop") { return "M7,7 H17 V4 L21,8 L17,12 V9 H7 V13 H5 V7 Z M17,17 H7 V20 L3,16 L7,12 V15 H17 V11 H19 V17 Z"; }
        if (name == "prev_key") { return "M5,5 H7 V19 H5 Z M18,5 L9,12 L18,19 Z"; }
        if (name == "next_key") { return "M17,5 H19 V19 H17 Z M6,5 L15,12 L6,19 Z"; }
        if (name == "record_dot") { return "M12,5 A7,7 0 1,0 12,19 A7,7 0 1,0 12,5 Z"; }
        // Unified crisp stroked 16x16 chevrons (matches native ComboBox dropdown chevron)
        if (name == "chevron_right") { return "M 6 3.5 L 10.5 8 L 6 12.5"; }
        if (name == "chevron_down") { return "M 3.5 6 L 8 10.5 L 12.5 6"; }
        if (name == "chevron_up") { return "M 3.5 10.5 L 8 6 L 12.5 10.5"; }
        if (name == "chevron_left") { return "M 10.5 3.5 L 6 8 L 10.5 12.5"; }
        if (name == "check") { return "M9.2,16.6 L4.6,12 L6.1,10.5 L9.2,13.6 L17.9,4.9 L19.4,6.4 Z"; }
        // Streamlined Inspector, Alignment, Typography, Storyboard & Diagnostics Icons
        if (name == "align_stretch_h") { return "M3,4 H5 V20 H3 Z M19,4 H21 V20 H19 Z M7,9 H17 V15 H7 Z"; }
        if (name == "align_stretch_v") { return "M4,3 H20 V5 H4 Z M4,19 H20 V21 H4 Z M9,7 H15 V17 H9 Z"; }
        if (name == "orient_v") { return "M5,4 H19 V9 H5 Z M5,11 H19 V15 H5 Z M5,17 H19 V20 H5 Z"; }
        if (name == "orient_h") { return "M4,5 H9 V19 H4 Z M11,5 H15 V19 H11 Z M17,5 H20 V19 H17 Z"; }
        if (name == "text_left") { return "M3,5 H21 V7 H3 Z M3,10 H15 V12 H3 Z M3,15 H19 V17 H3 Z M3,20 H13 V22 H3 Z"; }
        if (name == "text_center") { return "M3,5 H21 V7 H3 Z M6,10 H18 V12 H6 Z M4,15 H20 V17 H4 Z M7,20 H17 V22 H7 Z"; }
        if (name == "text_right") { return "M3,5 H21 V7 H3 Z M9,10 H21 V12 H9 Z M5,15 H21 V17 H5 Z M11,20 H21 V22 H11 Z"; }
        if (name == "text_wrap") { return "M3,5 H21 V7 H3 Z M3,11 H17 A3.5,3.5 0 0,1 17,18 H13 V20.5 L9.5,17 L13,13.5 V16 H17 A1.5,1.5 0 0,0 17,13 H3 Z M3,16 H8 V18 H3 Z"; }
        if (name == "sliders") { return "M3,6 H9 V8 H3 Z M13,6 H21 V8 H13 Z M9,4 H13 V10 H9 Z M3,11 H15 V13 H3 Z M19,11 H21 V13 H19 Z M15,9 H19 V15 H15 Z M3,16 H7 V18 H3 Z M11,16 H21 V18 H11 Z M7,14 H11 V20 H7 Z"; }
        if (name == "bolt") { return "M13,2 L4,14 H11 L10,22 L20,10 H13 Z"; }
        if (name == "database") { return "M5,5 C5,3.3 8.1,2 12,2 C15.9,2 19,3.3 19,5 V8 C19,9.7 15.9,11 12,11 C8.1,11 5,9.7 5,8 Z M5,10.5 C6.8,11.6 9.3,12.2 12,12.2 C14.7,12.2 17.2,11.6 19,10.5 V14 C19,15.7 15.9,17 12,17 C8.1,17 5,15.7 5,14 Z M5,16.5 C6.8,17.6 9.3,18.2 12,18.2 C14.7,18.2 17.2,17.6 19,16.5 V19 C19,20.7 15.9,22 12,22 C8.1,22 5,20.7 5,19 Z"; }
        if (name == "template") { return "M3,3 H21 V21 H3 Z M5,5 V9 H19 V5 Z M5,11 V19 H10 V11 Z M12,11 V19 H19 V11 Z"; }
        if (name == "fit_view") { return "M3,3 H9 V5 H5 V9 H3 Z M15,3 H21 V9 H19 V5 H15 Z M3,15 H5 V19 H9 V21 H3 Z M19,15 H21 V21 H15 V19 H19 Z M9,9 H15 V15 H9 Z"; }
        if (name == "auto_size") { return "M4,12 L8,8 V11 H16 V8 L20,12 L16,16 V13 H8 V16 Z M12,4 L15,7 H9 Z M12,20 L9,17 H15 Z"; }
        if (name == "code_dom") { return "M8,6 L3,12 L8,18 L9.5,16.5 L5.8,12 L9.5,7.5 Z M16,6 L21,12 L16,18 L14.5,16.5 L18.2,12 L14.5,7.5 Z M11,17 L13,7 H14.6 L12.6,17 Z"; }
        if (name == "keyframe_add") { return "M0,0 H0.01 V0.01 Z M24,24 H23.99 V23.99 Z M10,5 L17,12 L10,19 L3,12 Z M18,4 H20 V7 H23 V9 H20 V12 H18 V9 H15 V7 H18 Z"; }
        if (name == "keyframe_del") { return "M0,0 H0.01 V0.01 Z M24,24 H23.99 V23.99 Z M10,5 L17,12 L10,19 L3,12 Z M15,7 H23 V9 H15 Z"; }
        if (name == "diamond_solid") { return "M12,3 L21,12 L12,21 L3,12 Z"; }
        if (name == "diamond_hollow") { return "M12,4 L20,12 L12,20 L4,12 Z"; }
        if (name == "style_extract") { return "M3,4 H13 V10 H3 Z M11,14 H21 V20 H11 Z M15,6 H19 V12 H17 V8 H15 Z M5,12 H7 V16 H9 V18 H5 Z"; }
        if (name == "filter") { return "M3,4 H21 L14,12.5 V19 L10,21 V12.5 Z"; }
        if (name == "goto_code") { return "M5,5 H13 V7 H7 V17 H17 V11 H19 V19 H5 Z M14,5 H19 V10 H17 V8.4 L11.4,14 L10,12.6 L15.6,7 H14 Z"; }
        if (name == "event_handler_add") { return "M8,4 H6 C4.8,4 4,4.8 4,6 V10 L2.5,12 L4,14 V18 C4,19.2 4.8,20 6,20 H8 V18 H6 V13.3 L4.8,12 L6,10.7 V6 H8 Z M16,4 H18 C19.2,4 20,4.8 20,6 V10 L21.5,12 L20,14 V18 C20,19.2 19.2,20 18,20 H16 V18 H18 V13.3 L19.2,12 L18,10.7 V6 H16 Z M11,8.5 H13 V11 H15.5 V13 H13 V15.5 H11 V13 H8.5 V11 H11 Z"; }
        if (name == "event_handler_bound") { return "M8,4 H6 C4.8,4 4,4.8 4,6 V10 L2.5,12 L4,14 V18 C4,19.2 4.8,20 6,20 H8 V18 H6 V13.3 L4.8,12 L6,10.7 V6 H8 Z M16,4 H18 C19.2,4 20,4.8 20,6 V10 L21.5,12 L20,14 V18 C20,19.2 19.2,20 18,20 H16 V18 H18 V13.3 L19.2,12 L18,10.7 V6 H16 Z M8.5,11 H13.2 L11.4,9.2 L12.7,7.9 L16.6,11.8 L12.7,15.7 L11.4,14.4 L13.2,12.6 H8.5 Z"; }
        // Multi-Tool Sidebar Flyout Sub-Tool Icons & Bottom-Right Flyout Indicator
        if (name == "flyout_corner") { return "M14,22 L22,14 V22 Z"; }
        if (name == "shape_border") { return "M5,5 H19 A2,2 0 0,1 21,7 V17 A2,2 0 0,1 19,19 H5 A2,2 0 0,1 3,17 V7 A2,2 0 0,1 5,5 Z M6,8 V16 H18 V8 Z"; }
        if (name == "shape_ellipse") { return "M12,4 A8,8 0 1,0 12,20 A8,8 0 1,0 12,4 Z M12,6.5 A5.5,5.5 0 1,1 12,17.5 A5.5,5.5 0 1,1 12,6.5 Z"; }
        if (name == "shape_line") { return "M4,17 H7 V20 H4 Z M17,4 H20 V7 H17 Z M6.3,16.3 L16.3,6.3 L17.7,7.7 L7.7,17.7 Z"; }
        if (name == "pen_chamfer") { return "M6,4 H18 L21,7 V17 L18,20 H6 L3,17 V7 Z M7,6.5 L5.5,8 V16 L7,17.5 H17 L18.5,16 V8 L17,6.5 Z"; }
        if (name == "pen_hex") { return "M12,2.5 L20.5,7.2 V16.8 L12,21.5 L3.5,16.8 V7.2 Z M12,5 L6,8.4 V15.6 L12,19 L18,15.6 V8.4 Z"; }
        if (name == "layout_canvas") { return "M3,4 H21 V20 H3 Z M5,6 V18 H19 V6 Z M7,8 H12 V12 H7 Z M13,12 H17 V16 H13 Z"; }
        if (name == "layout_wrap") { return "M3,5 H9 V10 H3 Z M11,5 H17 V10 H11 Z M19,5 H21 V10 H19 Z M3,13 H10 V18 H3 Z M12,13 H19 V18 H12 Z"; }
        if (name == "layout_dock") { return "M3,3 H21 V7 H3 Z M3,9 H8 V21 H3 Z M10,9 H21 V21 H10 Z"; }
        if (name == "layout_scroll") { return "M3,4 H17 V20 H3 Z M5,6 V18 H15 V6 Z M19,4 H21 V20 H19 Z M18.5,7 H21.5 V13 H18.5 Z"; }
        if (name == "widget_textbox") { return "M3,6 H21 V18 H3 Z M5,8 V16 H19 V8 Z M8,10 H10 V14 H8 Z M7,9.5 H11 V10.5 H7 Z M7,13.5 H11 V14.5 H7 Z"; }
        if (name == "bone") { return "M6.5,3.5 A2.5,2.5 0 1,1 9,7.8 L16.2,15 A2.5,2.5 0 1,1 20.5,17.5 A2.5,2.5 0 1,1 16.2,20 A2.5,2.5 0 1,1 15,16.2 L7.8,9 A2.5,2.5 0 1,1 3.5,6.5 A2.5,2.5 0 1,1 6.5,3.5 Z"; }
        if (name == "ik_target" || name == "ik") { return "M11,2 H13 V6 H11 Z M11,18 H13 V22 H11 Z M2,11 H6 V13 H2 Z M18,11 H22 V13 H18 Z M12,7 L17,12 L12,17 L7,12 Z"; }
        if (name == "more_vert") { return "M0,0 H0.01 V0.01 Z M24,24 H23.99 V23.99 Z M10.6,4.2 H13.4 V7 H10.6 Z M10.6,10.6 H13.4 V13.4 H10.6 Z M10.6,17 H13.4 V19.8 H10.6 Z"; }
        if (name == "more_horiz") { return "M0,0 H0.01 V0.01 Z M24,24 H23.99 V23.99 Z M4.2,10.6 H7 V13.4 H4.2 Z M10.6,10.6 H13.4 V13.4 H10.6 Z M17,10.6 H19.8 V13.4 H17 Z"; }
        // Wave 1 Overhaul: Missing & New Workbench / Stage / Publish / Inspector SVG Icons (24x24 closed filled contours)
        if (name == "script_rs") { return "M3,4 H21 V20 H3 Z M5,6 V18 H10 V6 Z M14.8,8.5 L12,12 L14.8,15.5 L16,14.4 L14,12 L16,9.6 Z M17.2,8.5 L20,12 L17.2,15.5 L16,14.4 L18,12 L16,9.6 Z"; }
        if (name == "cursor") { return "M5.5,3 L5.5,19 L9.8,14.8 L12.8,21 L15,19.9 L12,13.8 H17.5 Z"; }
        if (name == "physics") { return "M5,2.5 H19 V4.5 H5 Z M6,6 H18 V8 L9.5,10.5 L18,13 V15 L9.5,17.5 H6 V15.5 L14.5,13 L6,10.5 V8.5 L14.5,6 Z M5,19.5 H19 V21.5 H5 Z"; }
        if (name == "hierarchy") { return "M3,3 H11 V8 H7 V11 H12 V9.5 H21 V13.5 H12 V12.5 H7 V17.5 H12 V16 H21 V20 H12 V19 H5 V8 H3 Z"; }
        if (name == "eject") { return "M12,4 L20,14 H4 Z M4,17 H20 V20 H4 Z"; }
        if (name == "package_export" || name == "build") { return "M11,3.5 L16,6.3 L11,9.1 L6,6.3 Z M4,8 L10,11.4 V19.5 L4,16.1 Z M12,19.5 V11.4 L18,8 V12 H16 V11.3 L14,12.4 V18.4 Z M15,14 H21 V20 H19 V17.4 L14.7,21.7 L13.3,20.3 L17.6,16 H15 Z"; }
        if (name == "external_edit") { return "M4,4 H12 V6 H6 V18 H18 V12 H20 V20 H4 Z M14,3 H21 V10 H19 V6.4 L11.7,13.7 L10.3,12.3 L17.6,5 H14 Z"; }
        if (name == "tree_view") { return "M3,4 H13 V7 H3 Z M7,9.5 H21 V12.5 H7 Z M7,14.5 H19 V17.5 H7 Z M11,19.5 H21 V22 H11 Z M4,7.5 H5.5 V16.5 H4 Z"; }
        if (name == "grid_view") { return "M3,3 H10.5 V10.5 H3 Z M13.5,3 H21 V10.5 H13.5 Z M3,13.5 H10.5 V21 H3 Z M13.5,13.5 H21 V21 H13.5 Z"; }
        if (name == "gizmo_rect") { return "M3,3 H7 V7 H3 Z M17,3 H21 V7 H17 Z M3,17 H7 V21 H3 Z M17,17 H21 V21 H17 Z M8,4.2 H16 V5.8 H8 Z M8,18.2 H16 V19.8 H8 Z M4.2,8 H5.8 V16 H4.2 Z M18.2,8 H19.8 V16 H18.2 Z M10.8,10.8 H13.2 V13.2 H10.8 Z"; }
        if (name == "pen") { return "M12,2 L19,14 L14,19 H10 L5,14 Z M11,9 A1.5,1.5 0 1,0 13,9 A1.5,1.5 0 1,0 11,9 Z M4,20 H20 V22 H4 Z"; }
        if (name == "mesh" || name == "mesh_deform") { return "M3,3 H7 V7 H3 Z M17,3 H21 V7 H17 Z M3,17 H7 V21 H3 Z M17,17 H21 V21 H17 Z M8,4.2 H16 V5.8 H8 Z M8,18.2 H16 V19.8 H8 Z M4.2,8 H5.8 V16 H4.2 Z M18.2,8 H19.8 V16 H18.2 Z M7.5,15.1 L15.1,7.5 L16.5,8.9 L8.9,16.5 Z"; }
        if (name == "weight" || name == "weight_paint") { return "M9,6 A3,3 0 0,1 15,6 H17 A5,5 0 0,0 7,6 Z M6,7 H18 L20,20 H4 Z"; }
        if (name == "onion" || name == "onion_skin") { return "M14,5 A7,7 0 1,1 14,19 A7,7 0 1,1 14,5 Z M6.5,6.5 A7.5,7.5 0 0,0 6.5,17.5 L5,19 A9.5,9.5 0 0,1 5,5 Z"; }
        if (name == "search") { return "M10,3 A7,7 0 1,0 10,17 A7,7 0 1,0 10,3 Z M10,5.5 A4.5,4.5 0 1,1 10,14.5 A4.5,4.5 0 1,1 10,5.5 Z M15.5,14 L21,19.5 L19.5,21 L14,15.5 Z"; }
        // Entities
        if (name == "scene_settings") { return "M10,1 H14 L14.8,4.2 L17.3,5.6 L20.4,4.7 L22.4,8.1 L20,10.4 V13.6 L22.4,15.9 L20.4,19.3 L17.3,18.4 L14.8,19.8 L14,23 H10 L9.2,19.8 L6.7,18.4 L3.6,19.3 L1.6,15.9 L4,13.6 V10.4 L1.6,8.1 L3.6,4.7 L6.7,5.6 L9.2,4.2 Z M12,8 A4,4 0 1,1 12,16 A4,4 0 1,1 12,8 Z"; }
        if (name == "entity_anchor") { return "M12,1.5 A3.25,3.25 0 1,0 12,8 A3.25,3.25 0 1,0 12,1.5 Z M12,3.4 A1.35,1.35 0 1,1 12,6.1 A1.35,1.35 0 1,1 12,3.4 Z M11,7.6 H13 V10 H16.2 V12 H13 V19.8 C16.5,19.4 19.1,17.7 20,14.9 L17.7,15.8 L19.7,11.8 L23,15.3 L22,15.6 C20.8,19.3 17.2,22 12,22 C6.8,22 3.2,19.3 2,15.6 L1,15.3 L4.3,11.8 L6.3,15.8 L4,14.9 C4.9,17.7 7.5,19.4 11,19.8 V12 H7.8 V10 H11 Z"; }
        if (name == "entity_empty") { return "M11.2,2 H12.8 V11.2 H22 V12.8 H12.8 V22 H11.2 V12.8 H2 V11.2 H11.2 Z M4.6,18.2 L10.2,12.6 L11.4,13.8 L5.8,19.4 Z M18.2,4.6 L19.4,5.8 L13.8,11.4 L12.6,10.2 Z"; }
        if (name == "light_dir") { return "M8,4 A5,5 0 1,0 8,14 A5,5 0 1,0 8,4 Z M8,6.2 A2.8,2.8 0 1,1 8,11.8 A2.8,2.8 0 1,1 8,6.2 Z M14.5,6 H20 V4.5 L22.5,7 L20,9.5 V8 H14.5 Z M14.5,12 H20 V10.5 L22.5,13 L20,15.5 V14 H14.5 Z M11,17 H18.5 V15.5 L21,18 L18.5,20.5 V19 H11 Z"; }
        if (name == "light_point") { return "M12,4 A5.5,5.5 0 0,1 15.5,13.8 V16 H8.5 V13.8 A5.5,5.5 0 0,1 12,4 Z M9,17.5 H15 V19.2 H9 Z M10.2,20.2 H13.8 V21.8 H10.2 Z M11.2,1 H12.8 V3 H11.2 Z M2,10.2 H4.2 V11.8 H2 Z M19.8,10.2 H22 V11.8 H19.8 Z M4.2,3.8 L5.4,2.6 L7,4.2 L5.8,5.4 Z M19.8,3.8 L18.2,5.4 L17,4.2 L18.6,2.6 Z"; }
        if (name == "light_spot") { return "M9,2 H15 V5.5 H9 Z M8.5,6.5 H15.5 L21,20 H3 Z M10.2,8.5 L6.2,18 H17.8 L13.8,8.5 Z"; }
        if (name == "world_env") { return "M12,3 A9,9 0 1,0 12,21 A9,9 0 1,0 12,3 Z M12,5 A7,7 0 0,1 18.7,10 H5.3 A7,7 0 0,1 12,5 Z M2,11.2 H22 V12.8 H2 Z M6.5,15 H17.5 V16.6 H6.5 Z M9,18 H15 V19.5 H9 Z"; }
        if (name == "particle") { return "M10,2 L12.2,7.8 L18,10 L12.2,12.2 L10,18 L7.8,12.2 L2,10 L7.8,7.8 Z M18.5,2 L19.5,4.5 L22,5.5 L19.5,6.5 L18.5,9 L17.5,6.5 L15,5.5 L17.5,4.5 Z M18,14.5 L19,17 L21.5,18 L19,19 L18,21.5 L17,19 L14.5,18 L17,17 Z"; }
        if (name == "rigidbody") { return "M12,2 L19,5.8 V12.2 L12,16 L5,12.2 V5.8 Z M12,4.1 L7,6.8 L12,9.5 L17,6.8 Z M11,16.5 H13 V19.5 H15.5 L12,23 L8.5,19.5 H11 Z"; }
        if (name == "character_3d") { return "M0,0 H0.01 V0.01 Z M24,24 H23.99 V23.99 Z M12,2.5 A3,3 0 1,0 12,8.5 A3,3 0 1,0 12,2.5 Z M8,12.5 A4,4 0 0,1 16,12.5 V17.5 A4,4 0 0,1 8,17.5 Z"; }
        if (name == "nav_agent") { return "M0,0 H0.01 V0.01 Z M24,24 H23.99 V23.99 Z M12,2 L20,21 L12,17 L4,21 Z"; }
        if (name == "ui_mount") { return "M2,4 H22 V20 H2 Z M4,6 V18 H20 V6 Z M6,8 H10 V9.6 H7.6 V12 H6 Z M14,8 H18 V12 H16.4 V9.6 H14 Z M6,12.8 H7.6 V14.4 H10 V16 H6 Z M16.4,12.8 H18 V16 H14 V14.4 H16.4 Z"; }
        // Assets & Folders
        if (name == "folder_open") { return "M2,5 H9 L11,7 H20 V10 H5.5 L2,18 V5 Z M5.8,11.5 H22.5 L19.5,19.5 H2.8 Z"; }
        if (name == "motion_amob") { return "M14.5,2.5 A2.2,2.2 0 1,0 14.5,6.9 A2.2,2.2 0 1,0 14.5,2.5 Z M9.5,7.2 L14.2,7.8 L18.5,10.5 L17.4,12.1 L14,10 L12.5,13.5 L16.5,16.5 L15,21.5 L13.1,20.9 L14.2,17.3 L10.8,14.8 L8.5,18.5 L4.5,19.5 L4,17.6 L7.2,16.8 L10.5,11.5 L8.8,9.4 L6.2,11.2 L5,9.6 Z"; }
        if (name == "image_tex") { return "M3,3 H21 V21 H3 Z M5,5 V19 H19 V5 Z M15.5,7.5 A2,2 0 1,0 15.5,11.5 A2,2 0 1,0 15.5,7.5 Z M6,17.5 L10.5,11.5 L13.5,15 L15.8,12.5 L18,17.5 Z"; }
        if (name == "mesh_3d") { return "M12,2 L21,7.5 L18,19.5 L6,19.5 L3,7.5 Z M11.2,4.8 L5.4,8.4 L11.2,11.4 Z M12.8,4.8 V11.4 L18.6,8.4 Z M5.3,10.2 L7.1,17.4 L10.9,13.1 Z M18.7,10.2 L13.1,13.1 L16.9,17.4 Z M12,14.2 L8.6,18.0 H15.4 Z"; }
        if (name == "data_json") { return "M9,4 H7 C5.5,4 4.5,5 4.5,6.5 V10 C4.5,11 3.8,11.5 2.5,11.5 V13.2 C3.8,13.2 4.5,13.7 4.5,14.7 V18.2 C4.5,19.7 5.5,20.7 7,20.7 H9 V18.8 H7.3 C6.7,18.8 6.4,18.5 6.4,17.9 V14.4 C6.4,13.2 5.8,12.6 4.9,12.35 C5.8,12.1 6.4,11.5 6.4,10.3 V6.8 C6.4,6.2 6.7,5.9 7.3,5.9 H9 Z M15,4 H17 C18.5,4 19.5,5 19.5,6.5 V10 C19.5,11 20.2,11.5 21.5,11.5 V13.2 C20.2,13.2 19.5,13.7 19.5,14.7 V18.2 C19.5,19.7 18.5,20.7 17,20.7 H15 V18.8 H16.7 C17.3,18.8 17.6,18.5 17.6,17.9 V14.4 C17.6,13.2 18.2,12.6 19.1,12.35 C18.2,12.1 17.6,11.5 17.6,10.3 V6.8 C17.6,6.2 17.3,5.9 16.7,5.9 H15 Z"; }
        if (name == "font_asset") { return "M7.5,4 L12.5,19 H10.2 L9.1,15.4 H4.9 L3.8,19 H1.5 L6.5,4 Z M7,7.2 L5.5,13.4 H8.5 Z M17.5,9 C20,9 21.5,10.3 21.5,12.8 V19 H19.5 V17.6 C18.8,18.6 17.6,19.2 16.2,19.2 C14.2,19.2 13,18 13,16.2 C13,14.3 14.5,13.2 17.2,13.2 H19.4 V12.7 C19.4,11.4 18.6,10.7 17.2,10.7 C16,10.7 15.2,11.2 14.9,12 H13.1 C13.5,10.2 15.1,9 17.5,9 Z M19.4,14.7 H17.4 C15.8,14.7 15,15.2 15,16.1 C15,17 15.7,17.6 16.8,17.6 C18.3,17.6 19.4,16.6 19.4,15.2 Z"; }
        if (name == "aeroproj") { return "M12,2 L21,7 V13 C21,17.5 17.2,20.8 12,22.5 C6.8,20.8 3,17.5 3,13 V7 Z M12,6.5 L7.5,12 L12,17.5 L16.5,12 Z M12,9.3 L14.2,12 L12,14.7 L9.8,12 Z"; }
        // UI & Symbols
        if (name == "list_columns") { return "M3,4 H9 V8 H3 Z M11,4 H16 V8 H11 Z M18,4 H21 V8 H18 Z M3,10 H9 V14 H3 Z M11,10 H16 V14 H11 Z M18,10 H21 V14 H18 Z M3,16 H9 V20 H3 Z M11,16 H16 V20 H11 Z M18,16 H21 V20 H18 Z"; }
        if (name == "asset_pick") { return "M11,1.5 H13 V4 H11 Z M11,20 H13 V22.5 H11 Z M1.5,11 H4 V13 H1.5 Z M20,11 H22.5 V13 H20 Z M12,4 A8,8 0 1,0 12,20 A8,8 0 1,0 12,4 Z M12,6.2 A5.8,5.8 0 1,1 12,17.8 A5.8,5.8 0 1,1 12,6.2 Z M12,9 A3,3 0 1,0 12,15 A3,3 0 1,0 12,9 Z"; }
        if (name == "restore_pane") { return "M8,3 H21 V16 H17 V14 H19 V5 H10 V7 H8 Z M3,8 H16 V21 H3 Z M5,10 V19 H14 V10 Z"; }
        if (name == "aero_logo") { return "M12,3 L20,20 H16.8 L14.9,15.6 H9.1 L7.2,20 H4 Z M12,8.6 L10.4,12.6 H13.6 Z"; }
        if (name == "dock_center") { return "M3,3 H21 V21 H3 Z M5,5 V19 H19 V5 Z M8,8 H16 V16 H8 Z"; }
        if (name == "dock_left") { return "M3,3 H21 V21 H3 Z M11,5 V19 H19 V5 Z"; }
        if (name == "dock_right") { return "M3,3 H21 V21 H3 Z M5,5 V19 H13 V5 Z"; }
        if (name == "dock_top") { return "M3,3 H21 V21 H3 Z M5,11 V19 H19 V11 Z"; }
        if (name == "dock_bottom") { return "M3,3 H21 V21 H3 Z M5,5 V13 H19 V5 Z"; }
        if (name == "sym_class") { return "M3,4 H11 V10 H3 Z M13,12 H21 V16 H13 Z M13,18 H21 V22 H13 Z M6,10 H8 V19 H13 V21 H6 Z M8,13 H13 V15 H8 Z"; }
        if (name == "sym_struct") { return "M3,4 H21 V9 H3 Z M3,12 H11 V20 H3 Z M13,12 H21 V20 H13 Z M5,14 V18 H9 V14 Z"; }
        if (name == "sym_enum") { return "M4,3 H20 V21 H4 Z M6,5 V19 H18 V5 Z M8,8 H16 V10 H8 Z M8,11.5 H16 V13.5 H8 Z M8,15 H13 V17 H8 Z"; }
        // Script outline: function, adjustable property, and field.
        if (name == "outline_method") { return "M14,4 C11,4 9.8,6 9.2,9 H6 V11 H8.8 L7.5,17 C7.2,18.6 6.5,19.4 5.1,19.4 H4 V21.5 H5.3 C8.2,21.5 9.4,19.5 10,17 L11.3,11 H15 V9 H11.8 C12.2,7.1 12.9,6.2 14.3,6.2 H16 V4 Z M17,9 L18.6,8 L22,13.5 L18.6,19 L17,18 L19.8,13.5 Z"; }
        if (name == "outline_property") { return "M3,6 H7 V4 H10 V6 H21 V8 H10 V10 H7 V8 H3 Z M3,12 H14 V10 H17 V12 H21 V14 H17 V16 H14 V14 H3 Z M3,18 H8 V16 H11 V18 H21 V20 H11 V22 H8 V20 H3 Z"; }
        if (name == "outline_field") { return "M4,5 H20 V19 H4 Z M6,7 V17 H18 V7 Z M8,9 H16 V11 H8 Z M8,13 H13 V15 H8 Z"; }
        if (name == "sym_fn") { return "M12,2.5 L20.5,7.2 V16.8 L12,21.5 L3.5,16.8 V7.2 Z M12,5 L6.2,8.2 L12,11.4 L17.8,8.2 Z M5.5,10.1 V15.6 L11,18.7 V13.2 Z M13,13.2 V18.7 L18.5,15.6 V10.1 Z"; }
        if (name == "sym_prop") { return "M18.5,5.5 L15.5,8.5 L13.5,6.5 L16.5,3.5 A5,5 0 0,0 10.5,10.5 L4,17 L7,20 L13.5,13.5 A5,5 0 0,0 18.5,5.5 Z"; }
        if (name == "sym_field") { return "M3,7 L12,3 L21,7 V17 L12,21 L3,17 Z M12,5.3 L6,8 L12,10.7 L18,8 Z M5,9.8 V15.6 L11,18.3 V12.5 Z"; }
        if (name == "vcs_dot") { return "M0,0 H0.01 V0.01 Z M24,24 H23.99 V23.99 Z M12,7 A5,5 0 1,0 12,17 A5,5 0 1,0 12,7 Z"; }
        if (name == "brush_bg") { return "M4.5,11.5 L11.2,4.8 L17.8,11.4 L11.1,18.1 Z M11.2,7.5 L7.2,11.5 H15.2 Z M19.2,13.4 C20.6,15.2 21.2,16.5 21.2,17.7 A2,2 0 0,1 17.2,17.7 C17.2,16.5 17.8,15.2 19.2,13.4 Z M3,20 H21 V22 H3 Z"; }
        if (name == "brush_border") { return "M3,3 H21 V21 H3 Z M5.8,5.8 V18.2 H18.2 V5.8 Z"; }
        if (name == "brush_text") { return "M4,3.5 H20 V6.7 H13.6 V17.2 H10.4 V6.7 H4 Z M5,19.5 H19 V21.5 H5 Z"; }
        if (name == "widget_progress") { return "M2,7 H22 V17 H2 Z M4,9 V15 H20 V9 Z M5.2,10.2 H13.5 V13.8 H5.2 Z"; }
        return "M5,5 H19 V19 H5 Z";
    }

    public bool IsStrokedIcon(string iconName) {
        return iconName == "close" || iconName == "diamond_hollow" ||
               iconName == "chevron_down" || iconName == "chevron_right" ||
               iconName == "chevron_up" || iconName == "chevron_left";
    }

    public Path MakeVectorIcon(string iconName, float size, string brushKey) {
        var p = new Path(this.VectorIconSvg(iconName));
        p.Width = size;
        p.Height = size;
        p.Stretch = Stretch.Uniform;
        p.HorizontalAlignment = HorizontalAlignment.Center;
        p.VerticalAlignment = VerticalAlignment.Center;
        p.IsHitTestVisible = false;
        if (this.IsStrokedIcon(iconName)) {
            p.Fill = Brushes.Transparent();
            if (iconName == "close" || iconName == "diamond_hollow") {
                p.StrokeThickness = 2.0f;
            } else if (iconName == "chevron_down" || iconName == "chevron_right" ||
                       iconName == "chevron_up" || iconName == "chevron_left") {
                p.StrokeThickness = 1.4f;
            } else {
                p.StrokeThickness = 1.6f;
            }
            p.Stroke = this.ThemeBrush(brushKey);
            p.SetResourceReference("Stroke", brushKey);
        } else {
            p.Fill = this.ThemeBrush(brushKey);
            p.SetResourceReference("Fill", brushKey);
        }
        return p;
    }

    public StackPanel MakeDualIconLabelContent(string iconName, string locKey, string fallbackText, string iconBrushKey, string textBrushKey, float iconSize) {
        var row = new StackPanel();
        row.Orientation = Orientation.Horizontal;
        row.Spacing = 4.0f;
        row.VerticalAlignment = VerticalAlignment.Center;
        row.IsHitTestVisible = false;
        Path ic = this.MakeVectorIcon(iconName, iconSize, iconBrushKey);
        ic.VerticalAlignment = VerticalAlignment.Center;
        var txt = new TextBlock();
        if (locKey != null && locKey.Length > 0) {
            txt.Text = this.LocText(locKey, fallbackText);
            txt.SetResourceReference("Text", locKey);
        } else {
            txt.Text = fallbackText == null ? "" : fallbackText;
        }
        txt.SetResourceReference("Foreground", textBrushKey);
        txt.FontSize = 11.0f;
        txt.VerticalAlignment = VerticalAlignment.Center;
        txt.IsHitTestVisible = false;
        row.AddChild(ic);
        row.AddChild(txt);
        return row;
    }

    public StackPanel MakeIconLabelContent(string iconName, string locKey, string fallbackText, string fgKey, float iconSize) {
        return this.MakeDualIconLabelContent(iconName, locKey, fallbackText, fgKey, fgKey, iconSize);
    }

    private void ReplaceButtonContentSafely(Button btn, UIElement nextContent) {
        if (btn == null) { return; }
        UIElement oldContent = btn.Content as UIElement;
        btn.SetContent(nextContent);
        if (oldContent != null && oldContent != nextContent) {
            oldContent.DisposeSubtree();
        }
    }

    public void ClearPanelChildrenSafely(Panel panel) {
        if (panel == null) { return; }
        // Children() aliases the live array; ClearChildren() clears that
        // instance in place. Snapshot the child references before detaching.
        UIElement[] children = panel.Children();
        int count = children.Length;
        if (count == 0) { return; }
        UIElement[] old = new UIElement[count];
        for (int i = 0; i < count; i += 1) { old[i] = children[i]; }
        panel.ClearChildren();
        for (int i = 0; i < count; i += 1) {
            UIElement retired = old[i];
            // An Unloaded callback is allowed to reparent a child. It is
            // no longer owned by the panel and must not be destroyed here.
            if (retired != null && retired.Parent == null) { retired.DisposeSubtree(); }
        }
    }

    public void SetIconButtonContent(Button btn, string iconName, string locKey, string fallbackText, string fgKey, float iconSize) {
        if (btn == null) { return; }
        this.ReplaceButtonContentSafely(btn, this.MakeIconLabelContent(iconName, locKey, fallbackText, fgKey, iconSize));
    }

    public void SetPureIconButtonContent(Button btn, string iconName, string iconBrushKey, float iconSize) {
        if (btn == null) { return; }
        btn.Padding = new Thickness(0.0f);
        btn.MarkLocalProperty("Padding");
        this.ReplaceButtonContentSafely(btn, this.MakeVectorIcon(iconName, iconSize, iconBrushKey));
    }

    public void SetIconChipContent(Button btn, string iconName, string labelText, string iconBrushKey, string textBrushKey, float iconSize) {
        if (btn == null) { return; }
        this.ReplaceButtonContentSafely(btn, this.MakeDualIconLabelContent(iconName, "", labelText, iconBrushKey, textBrushKey, iconSize));
    }

    public void SetDualIconButtonContent(Button btn, string iconName, string locKey, string fallbackText, string iconBrushKey, string textBrushKey, float iconSize) {
        if (btn == null) { return; }
        this.ReplaceButtonContentSafely(btn, this.MakeDualIconLabelContent(iconName, locKey, fallbackText, iconBrushKey, textBrushKey, iconSize));
    }

    public StackPanel MakeDropdownLabelContent(string label, string textBrushKey, float fontSize) {
        var row = new StackPanel();
        row.Orientation = Orientation.Horizontal;
        row.Spacing = 5.0f;
        row.VerticalAlignment = VerticalAlignment.Center;
        row.IsHitTestVisible = false;
        var txt = new TextBlock(label == null ? "" : label);
        txt.FontSize = fontSize;
        txt.VerticalAlignment = VerticalAlignment.Center;
        txt.IsHitTestVisible = false;
        string fgKey = (textBrushKey == null || textBrushKey.Length == 0) ? "Theme.TextSecondary" : textBrushKey;
        txt.Foreground = this.ThemeBrush(fgKey);
        txt.SetResourceReference("Foreground", fgKey);
        Path chev = this.MakeVectorIcon("chevron_down", 8.5f, "Theme.TextMuted");
        chev.VerticalAlignment = VerticalAlignment.Center;
        row.AddChild(txt);
        row.AddChild(chev);
        return row;
    }

    public Grid MakeStretchDropdownContent(string label, string textBrushKey, float fontSize) {
        var g = new Grid();
        g.SetColumnDefinitions("*,12");
        g.ColumnSpacing = 4.0f;
        g.ClipToBounds = true;
        g.IsHitTestVisible = false;
        var txt = new TextBlock(label == null ? "" : label);
        txt.FontSize = fontSize;
        txt.TextTrimming = TextTrimming.CharacterEllipsis;
        txt.VerticalAlignment = VerticalAlignment.Center;
        txt.IsHitTestVisible = false;
        string fgKey = (textBrushKey == null || textBrushKey.Length == 0) ? "Theme.TextSecondary" : textBrushKey;
        txt.Foreground = this.ThemeBrush(fgKey);
        txt.SetResourceReference("Foreground", fgKey);
        UIElement.SetGridColumn(txt, 0);
        Path chev = this.MakeVectorIcon("chevron_down", 8.5f, "Theme.TextMuted");
        UIElement.SetGridColumn(chev, 1);
        g.AddChild(txt);
        g.AddChild(chev);
        return g;
    }

    public void SetDropdownButtonLabel(Button btn, string label, string fgTok) {
        if (btn == null) { return; }
        float fs = (btn.FontSize > 4.0f && !ParseUtil.IsNaN(btn.FontSize)) ? btn.FontSize : 10.5f;
        if (btn.HorizontalContentAlignment == HorizontalAlignment.Stretch) {
            this.ReplaceButtonContentSafely(btn, this.MakeStretchDropdownContent(label, fgTok, fs));
        } else {
            this.ReplaceButtonContentSafely(btn, this.MakeDropdownLabelContent(label, fgTok, fs));
        }
    }

    public StackPanel MakeIconDropdownLabelContent(string iconName, string label, string iconBrushKey, string textBrushKey, float iconSize, float fontSize) {
        var row = new StackPanel();
        row.Orientation = Orientation.Horizontal;
        row.Spacing = 5.0f;
        row.VerticalAlignment = VerticalAlignment.Center;
        row.IsHitTestVisible = false;
        if (iconName != null && iconName.Length > 0) {
            string icKey = (iconBrushKey == null || iconBrushKey.Length == 0) ? "Theme.TextSecondary" : iconBrushKey;
            Path ic = this.MakeVectorIcon(iconName, iconSize, icKey);
            ic.VerticalAlignment = VerticalAlignment.Center;
            row.AddChild(ic);
        }
        if (label != null && label.Length > 0) {
            var txt = new TextBlock(label);
            txt.FontSize = fontSize;
            txt.VerticalAlignment = VerticalAlignment.Center;
            txt.IsHitTestVisible = false;
            string fgKey = (textBrushKey == null || textBrushKey.Length == 0) ? "Theme.TextSecondary" : textBrushKey;
            txt.Foreground = this.ThemeBrush(fgKey);
            txt.SetResourceReference("Foreground", fgKey);
            row.AddChild(txt);
        }
        Path chev = this.MakeVectorIcon("chevron_down", 8.5f, "Theme.TextMuted");
        chev.VerticalAlignment = VerticalAlignment.Center;
        row.AddChild(chev);
        return row;
    }

    public Button MakeIconDropdownButton(string iconName, string label, string tooltip, string bgTok, string iconTok, string fgTok) {
        var btn = this.MakeDropdownButton(label, tooltip, bgTok, fgTok);
        this.ReplaceButtonContentSafely(btn, this.MakeIconDropdownLabelContent(iconName, label, iconTok, fgTok, 12.0f, 10.5f));
        return btn;
    }

    public void SetIconDropdownButtonContent(Button btn, string iconName, string label, string iconTok, string fgTok) {
        if (btn == null) { return; }
        float fs = (btn.FontSize > 4.0f && !ParseUtil.IsNaN(btn.FontSize)) ? btn.FontSize : 10.5f;
        this.ReplaceButtonContentSafely(btn, this.MakeIconDropdownLabelContent(iconName, label, iconTok, fgTok, 12.0f, fs));
    }

    public void SetExpanderButtonContent(Button btn, bool expanded, string label, string fgTok) {
        if (btn == null) { return; }
        var row = new StackPanel();
        row.Orientation = Orientation.Horizontal;
        row.Spacing = 5.0f;
        row.VerticalAlignment = VerticalAlignment.Center;
        row.IsHitTestVisible = false;
        Path chev = this.MakeVectorIcon(expanded ? "chevron_down" : "chevron_right", 8.5f, "Theme.TextMuted");
        chev.VerticalAlignment = VerticalAlignment.Center;
        var txt = new TextBlock(label == null ? "" : label);
        txt.FontSize = 10.0f;
        txt.VerticalAlignment = VerticalAlignment.Center;
        txt.IsHitTestVisible = false;
        string fgKey = (fgTok == null || fgTok.Length == 0) ? "Theme.TextSecondary" : fgTok;
        txt.Foreground = this.ThemeBrush(fgKey);
        txt.SetResourceReference("Foreground", fgKey);
        row.AddChild(chev);
        row.AddChild(txt);
        this.ReplaceButtonContentSafely(btn, row);
    }
}
