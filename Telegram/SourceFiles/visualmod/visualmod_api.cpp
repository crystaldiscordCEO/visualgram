#define VISUALMOD_STRINGIFY(value) #value
#define VISUALMOD_TEXT(value) VISUALMOD_STRINGIFY(value)

extern const int ApiId = TDESKTOP_API_ID;
extern const char *const ApiHash = VISUALMOD_TEXT(TDESKTOP_API_HASH);
