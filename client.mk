include build/pjproject-2.16/build.mak
CROSS=x86_64-w64-mingw32
APP ?= app.cpp
OUT ?= dist/PlainSIP.exe
$(OUT): $(APP) app.cpp sip.h ui.h phone.h app.rc app.manifest phone.ico client.mk
	$(CROSS)-windres -I. app.rc -o build/app.o
	$(CROSS)-g++ -std=c++17 -municode -mwindows -static -s -DNDEBUG -DUNICODE -D_UNICODE -DNOMINMAX $(APP_CFLAGS) $(EXTRA) $(APP) build/app.o -o $@ $(APP_LDFLAGS) $(APP_LDLIBS) -lcrypt32 -lcomctl32 -liphlpapi -luuid -lgdiplus
