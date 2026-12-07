#pragma once

#ifndef IDC_STATIC
#define IDC_STATIC                      (-1)
#endif

#define IDI_APP_ICON                    101

// Commands
#define IDM_FILE_OPEN                   200
#define IDM_PREV_IMAGE                  201
#define IDM_NEXT_IMAGE                  202
#define IDM_FIRST_IMAGE                 203
#define IDM_LAST_IMAGE                  204

#define IDM_VIEW_FIT                    210
#define IDM_VIEW_FIT_ALWAYS             211
#define IDM_VIEW_100                    212
#define IDM_VIEW_FIT_WIDTH              213
#define IDM_VIEW_FIT_HEIGHT             214
#define IDM_VIEW_FULLSCREEN             215

#define IDM_ZOOM_IN                     220
#define IDM_ZOOM_OUT                    221
#define IDM_ROTATE_CW                   222
#define IDM_ROTATE_CCW                  223
#define IDM_FLIP_H                      224
#define IDM_FLIP_V                      225

#define IDM_EXIF_VIEW                   230
#define IDM_FILE_COPY                   240
#define IDM_FILE_COPY_PATH              241
#define IDM_FILE_DELETE                 242
#define IDM_FILE_EXPLORER               243

#define IDM_SETTINGS                    250
#define IDM_EXIT                        251
#define IDM_CHECK_UPDATE                252
#define IDM_IMAGE_EDIT                  260

// Comic View Commands
#define IDM_COMIC_TWO_PAGE              270
#define IDM_COMIC_RTL                   271
#define IDM_COMIC_LTR                   272
#define IDM_COMIC_COVER                 273
#define IDM_COMIC_OPEN_FILE             274
#define IDM_COMIC_OPEN_FOLDER           275
#define IDM_COMIC_SPLIT_WIDE            276

// Exif Dialog Controls
#define IDD_EXIF_DIALOG                 300
#define IDC_EXIF_LIST                   301
#define IDC_EDT_DATETIME                302
#define IDC_EDT_CAMERA                  303
#define IDC_EDT_DESC                    304
#define IDC_EDT_ARTIST                  305
#define IDC_BTN_SAVE_EXIF               306
#define IDC_BTN_CLOSE_EXIF              307
#define IDC_LBL_DATETIME                308
#define IDC_LBL_CAMERA                  309
#define IDC_LBL_DESC                    310
#define IDC_LBL_ARTIST                  311
#define IDC_BTN_RESET_EXIF              312
#define IDC_GRP_EXIF_EDIT               313
#define IDC_BTN_EXIF_PREV               314
#define IDC_BTN_EXIF_NEXT               315

// Settings Dialog Controls
#define IDD_SETTINGS_DIALOG             400
#define IDC_LST_EXTENSIONS              401
#define IDC_BTN_SELECT_ALL              402
#define IDC_BTN_DESELECT_ALL            403
#define IDC_BTN_APPLY_ASSOC             404
#define IDC_BTN_WIN11_SETTINGS          405
#define IDC_CMB_WHEEL_ACTION            406
#define IDC_CMB_DEFAULT_VIEW            407
#define IDC_CMB_BG_COLOR                408
#define IDC_CHK_AUTO_ROTATE             409
#define IDC_BTN_SETTINGS_OK             410
#define IDC_BTN_SETTINGS_CANCEL         411
#define IDC_GRP_ASSOC                   412
#define IDC_GRP_VIEWER                  413
#define IDC_LBL_WHEEL                   414
#define IDC_LBL_DEFVIEW                 415
#define IDC_LBL_BG                      416
#define IDC_CHK_SHOW_OVERLAY            417
#define IDD_SETTINGS_TAB_ASSOC          420
#define IDD_SETTINGS_TAB_VIEWER         421
#define IDC_TAB_SETTINGS                422
#define IDC_CHK_SHELL_CONTEXT_MENU      423
#define IDC_GRP_SHELL_MENU              424
#define IDC_LBL_SHELL_HINT              425
#define IDC_GRP_VIEW_INPUT              426
#define IDC_GRP_VIEW_OPTIONS            427

// Batch Editor Controls
#define IDC_BATCH_LIST                  501
#define IDC_BATCH_BTN_ADDFILE           502
#define IDC_BATCH_BTN_ADDFOLDER         503
#define IDC_BATCH_BTN_DELFILE           504
#define IDC_BATCH_BTN_CLEAR             505
#define IDC_BATCH_PREVIEW               506

#define IDC_BATCH_CHK_RESIZE            510
#define IDC_BATCH_RAD_RESIZE_PCT        511
#define IDC_BATCH_RAD_RESIZE_EXACT      512
#define IDC_BATCH_RAD_RESIZE_AXIS       513
#define IDC_BATCH_EDT_PCT               514
#define IDC_BATCH_EDT_WIDTH             515
#define IDC_BATCH_EDT_HEIGHT            516
#define IDC_BATCH_CHK_ASPECT            517
#define IDC_BATCH_CMB_AXIS              518
#define IDC_BATCH_EDT_AXIS              519

#define IDC_BATCH_CMB_ROTATE            520
#define IDC_BATCH_CHK_FLIPH             521
#define IDC_BATCH_CHK_FLIPV             522

#define IDC_BATCH_CMB_FORMAT            530
#define IDC_BATCH_EDT_QUALITY           531

#define IDC_BATCH_RAD_DEST_SAME         540
#define IDC_BATCH_RAD_DEST_CUSTOM       541
#define IDC_BATCH_EDT_DEST_PATH         542
#define IDC_BATCH_BTN_DEST_BROWSE       543

#define IDC_BATCH_RAD_NAME_ORIG         550
#define IDC_BATCH_RAD_NAME_PREFIX       551
#define IDC_BATCH_RAD_NAME_SUFFIX       552
#define IDC_BATCH_RAD_NAME_SEQ          553
#define IDC_BATCH_EDT_PREFIX            554
#define IDC_BATCH_EDT_SUFFIX            555
#define IDC_BATCH_EDT_SEQ_BASE          556

#define IDC_BATCH_PROGRESS              560
#define IDC_BATCH_LBL_STATUS            561
#define IDC_BATCH_BTN_CONVERT_SEL       562
#define IDC_BATCH_BTN_CONVERT_ALL       563
#define IDC_BATCH_BTN_CLOSE             564
