#import <TargetConditionals.h>
#if TARGET_OS_IOS

#import <Foundation/Foundation.h>
#import <UIKit/UIKit.h>
#include <zlib.h>
#include <cstdio>
#include <cstring>
#include <cstdint>
#include <vector>
#include <string>
#include "platform/iOS/IOSBootstrap.h"

namespace {

static NSString* const kDefaultAssetsUrl = @"http://192.168.1.222:8097/mu_assets.zip";
static NSString* const kPrefsUrlKey      = @"mu97k_ios_assets_url";

static uint16_t ReadU16(const uint8_t* p) {
    return static_cast<uint16_t>(p[0]) | (static_cast<uint16_t>(p[1]) << 8);
}

static uint32_t ReadU32(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) |
           (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) |
           (static_cast<uint32_t>(p[3]) << 24);
}

static bool HasCoreAssets(NSString* docsDir) {
    NSFileManager* fm = [NSFileManager defaultManager];
    BOOL isDir = NO;
    NSString* systemDir = [docsDir stringByAppendingPathComponent:@"System"];
    NSString* loginTex  = [docsDir stringByAppendingPathComponent:@"Content/ui/login/0account_new.ozt"];
    return ([fm fileExistsAtPath:systemDir isDirectory:&isDir] && isDir) &&
           [fm fileExistsAtPath:loginTex];
}

static NSString* ReadSavedAssetsUrl(NSString* docsDir) {
    NSString* iniPath = [docsDir stringByAppendingPathComponent:@"Config.ini"];
    NSString* text = [NSString stringWithContentsOfFile:iniPath encoding:NSUTF8StringEncoding error:nil];
    if (text) {
        BOOL inUpdate = NO;
        for (NSString* rawLine in [text componentsSeparatedByCharactersInSet:[NSCharacterSet newlineCharacterSet]]) {
            NSString* line = [rawLine stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceCharacterSet]];
            if (line.length == 0 || [line hasPrefix:@";"] || [line hasPrefix:@"#"]) continue;
            if ([line hasPrefix:@"["] && [line hasSuffix:@"]"]) {
                inUpdate = [[line lowercaseString] isEqualToString:@"[update]"];
                continue;
            }
            if (!inUpdate) continue;
            NSRange eq = [line rangeOfString:@"="];
            if (eq.location == NSNotFound) continue;
            NSString* k = [[[line substringToIndex:eq.location] stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceCharacterSet]] lowercaseString];
            NSString* v = [[line substringFromIndex:eq.location + 1] stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceCharacterSet]];
            if ([k isEqualToString:@"assetsurl"] && v.length > 7) return v;
            if ([k isEqualToString:@"url"] && v.length > 7) {
                NSRange r = [v rangeOfString:@"/version.json"];
                if (r.location != NSNotFound) {
                    return [[v substringToIndex:r.location] stringByAppendingString:@"/mu_assets.zip"];
                }
            }
        }
    }
    NSString* saved = [[NSUserDefaults standardUserDefaults] stringForKey:kPrefsUrlKey];
    if (saved && saved.length > 7) return saved;
    return kDefaultAssetsUrl;
}

// Minimal, zero-dependency ZIP extractor using system libz (supports STORE=0 and DEFLATE=8).
// Preserves an existing Config.ini in destDir so user edits survive re-extraction.
static bool ExtractZipToDirectory(NSString* zipPath, NSString* destDir,
                                  void (^progressCb)(float frac, NSString* msg),
                                  NSString** outError) {
    FILE* fp = std::fopen(zipPath.fileSystemRepresentation, "rb");
    if (!fp) {
        if (outError) *outError = @"Không mở được file mu_assets.zip vừa tải.";
        return false;
    }
    std::fseek(fp, 0, SEEK_END);
    const long fileSize = std::ftell(fp);
    if (fileSize < 22) {
        std::fclose(fp);
        if (outError) *outError = @"File mu_assets.zip bị lỗi hoặc quá nhỏ.";
        return false;
    }

    // Locate End of Central Directory (EOCD) signature 0x06054b50 in last 64KB
    const long searchLen = fileSize < 65557 ? fileSize : 65557;
    std::vector<uint8_t> tail(static_cast<size_t>(searchLen));
    std::fseek(fp, fileSize - searchLen, SEEK_SET);
    if (std::fread(tail.data(), 1, tail.size(), fp) != tail.size()) {
        std::fclose(fp);
        if (outError) *outError = @"Lỗi đọc phần cuối file ZIP.";
        return false;
    }
    long eocdIdx = -1;
    for (long i = searchLen - 22; i >= 0; --i) {
        if (tail[i] == 0x50 && tail[i + 1] == 0x4b && tail[i + 2] == 0x05 && tail[i + 3] == 0x06) {
            eocdIdx = i;
            break;
        }
    }
    if (eocdIdx < 0) {
        std::fclose(fp);
        if (outError) *outError = @"File tải về không phải định dạng ZIP hợp lệ (kiểm tra lại server OTA).";
        return false;
    }

    const uint16_t totalEntries = ReadU16(tail.data() + eocdIdx + 10);
    const uint32_t cdSize       = ReadU32(tail.data() + eocdIdx + 12);
    const uint32_t cdOffset     = ReadU32(tail.data() + eocdIdx + 16);
    if (cdOffset + cdSize > static_cast<uint64_t>(fileSize)) {
        std::fclose(fp);
        if (outError) *outError = @"Cấu trúc Central Directory của file ZIP không hợp lệ.";
        return false;
    }

    std::vector<uint8_t> cd(cdSize);
    std::fseek(fp, static_cast<long>(cdOffset), SEEK_SET);
    if (std::fread(cd.data(), 1, cd.size(), fp) != cd.size()) {
        std::fclose(fp);
        if (outError) *outError = @"Lỗi đọc mục lục file ZIP.";
        return false;
    }

    NSFileManager* fm = [NSFileManager defaultManager];
    std::vector<uint8_t> inBuf(65536);
    std::vector<uint8_t> outBuf(65536);
    size_t pos = 0;
    uint32_t extracted = 0;

    while (pos + 46 <= cd.size()) {
        if (ReadU32(cd.data() + pos) != 0x02014b50u) break;
        const uint16_t method     = ReadU16(cd.data() + pos + 10);
        const uint32_t compSize   = ReadU32(cd.data() + pos + 20);
        const uint16_t nameLen    = ReadU16(cd.data() + pos + 28);
        const uint16_t extraLen   = ReadU16(cd.data() + pos + 30);
        const uint16_t commentLen = ReadU16(cd.data() + pos + 32);
        const uint32_t lfhOffset  = ReadU32(cd.data() + pos + 42);
        if (pos + 46 + nameLen > cd.size()) break;

        std::string rawName(reinterpret_cast<const char*>(cd.data() + pos + 46), nameLen);
        pos += 46 + nameLen + extraLen + commentLen;

        // Normalize slashes and block path traversal
        for (char& c : rawName) if (c == '\\') c = '/';
        while (!rawName.empty() && rawName.front() == '/') rawName.erase(rawName.begin());
        if (rawName.empty() || rawName.find("..") != std::string::npos) continue;

        NSString* relPath = [NSString stringWithUTF8String:rawName.c_str()];
        if (!relPath) continue;
        NSString* fullPath = [destDir stringByAppendingPathComponent:relPath];

        if (rawName.back() == '/') {
            [fm createDirectoryAtPath:fullPath withIntermediateDirectories:YES attributes:nil error:nil];
            ++extracted;
            continue;
        }

        // Preserve existing Config.ini
        if ([[relPath lowercaseString] isEqualToString:@"config.ini"] && [fm fileExistsAtPath:fullPath]) {
            ++extracted;
            continue;
        }

        NSString* parentDir = [fullPath stringByDeletingLastPathComponent];
        [fm createDirectoryAtPath:parentDir withIntermediateDirectories:YES attributes:nil error:nil];

        // Read local file header to find exact data offset
        uint8_t lfh[30];
        std::fseek(fp, static_cast<long>(lfhOffset), SEEK_SET);
        if (std::fread(lfh, 1, 30, fp) != 30 || ReadU32(lfh) != 0x04034b50u) continue;
        const uint16_t lfhNameLen  = ReadU16(lfh + 26);
        const uint16_t lfhExtraLen = ReadU16(lfh + 28);
        std::fseek(fp, static_cast<long>(lfhOffset) + 30 + lfhNameLen + lfhExtraLen, SEEK_SET);

        FILE* outFp = std::fopen(fullPath.fileSystemRepresentation, "wb");
        if (!outFp) continue;

        bool ok = true;
        if (method == 0) {
            uint32_t remain = compSize;
            while (remain > 0) {
                const size_t chunk = remain < inBuf.size() ? remain : inBuf.size();
                if (std::fread(inBuf.data(), 1, chunk, fp) != chunk) { ok = false; break; }
                if (std::fwrite(inBuf.data(), 1, chunk, outFp) != chunk) { ok = false; break; }
                remain -= static_cast<uint32_t>(chunk);
            }
        } else if (method == 8) {
            z_stream zs{};
            if (inflateInit2(&zs, -MAX_WBITS) == Z_OK) {
                uint32_t remain = compSize;
                int zret = Z_OK;
                while (remain > 0 && zret != Z_STREAM_END) {
                    const size_t chunk = remain < inBuf.size() ? remain : inBuf.size();
                    if (std::fread(inBuf.data(), 1, chunk, fp) != chunk) { ok = false; break; }
                    remain -= static_cast<uint32_t>(chunk);
                    zs.next_in = inBuf.data();
                    zs.avail_in = static_cast<uInt>(chunk);
                    while (zs.avail_in > 0 && zret != Z_STREAM_END) {
                        zs.next_out = outBuf.data();
                        zs.avail_out = static_cast<uInt>(outBuf.size());
                        zret = inflate(&zs, Z_NO_FLUSH);
                        if (zret != Z_OK && zret != Z_STREAM_END) { ok = false; break; }
                        const size_t have = outBuf.size() - zs.avail_out;
                        if (have > 0 && std::fwrite(outBuf.data(), 1, have, outFp) != have) { ok = false; break; }
                    }
                    if (!ok) break;
                }
                inflateEnd(&zs);
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }
        std::fclose(outFp);

        ++extracted;
        if (progressCb && (extracted % 64 == 0 || extracted == totalEntries)) {
            const float frac = totalEntries > 0 ? (float)extracted / (float)totalEntries : 1.0f;
            NSString* msg = [NSString stringWithFormat:@"Đang giải nén dữ liệu: %u / %u file (%.0f%%)",
                             extracted, (unsigned)totalEntries, frac * 100.0f];
            progressCb(frac, msg);
        }
    }

    std::fclose(fp);
    if (!HasCoreAssets(destDir)) {
        if (outError) *outError = @"Giải nén xong nhưng thiếu thư mục System/ hoặc Content/.";
        return false;
    }
    return true;
}

} // namespace

@interface MuIOSBootstrapVC : UIViewController <NSURLSessionDownloadDelegate, UITextFieldDelegate>
@property (nonatomic, copy) NSString* docsDir;
@property (nonatomic, strong) UILabel* titleLabel;
@property (nonatomic, strong) UILabel* statusLabel;
@property (nonatomic, strong) UITextField* urlField;
@property (nonatomic, strong) UIProgressView* progressView;
@property (nonatomic, strong) UIButton* downloadBtn;
@property (nonatomic, strong) NSURLSession* session;
@property (nonatomic, strong) NSURLSessionDownloadTask* activeTask;
@property (nonatomic, assign) BOOL finished;
@property (nonatomic, assign) BOOL succeeded;
@end

@implementation MuIOSBootstrapVC

- (UIInterfaceOrientationMask)supportedInterfaceOrientations {
    return UIInterfaceOrientationMaskLandscape;
}

- (void)viewDidLoad {
    [super viewDidLoad];
    self.view.backgroundColor = [UIColor colorWithRed:0.07 green:0.08 blue:0.11 alpha:1.0];

    UIStackView* stack = [[UIStackView alloc] init];
    stack.axis = UILayoutConstraintAxisVertical;
    stack.spacing = 14.0;
    stack.alignment = UIStackViewAlignmentFill;
    stack.translatesAutoresizingMaskIntoConstraints = NO;
    [self.view addSubview:stack];

    [NSLayoutConstraint activateConstraints:@[
        [stack.centerXAnchor constraintEqualToAnchor:self.view.centerXAnchor],
        [stack.centerYAnchor constraintEqualToAnchor:self.view.centerYAnchor],
        [stack.widthAnchor constraintLessThanOrEqualToConstant:520.0],
        [stack.leadingAnchor constraintGreaterThanOrEqualToAnchor:self.view.safeAreaLayoutGuide.leadingAnchor constant:24.0],
        [stack.trailingAnchor constraintLessThanOrEqualToAnchor:self.view.safeAreaLayoutGuide.trailingAnchor constant:-24.0],
    ]];

    self.titleLabel = [[UILabel alloc] init];
    self.titleLabel.text = @"MU Online 0.97K — Cài đặt dữ liệu lần đầu";
    self.titleLabel.textColor = [UIColor colorWithRed:0.98 green:0.84 blue:0.42 alpha:1.0];
    self.titleLabel.font = [UIFont boldSystemFontOfSize:20.0];
    self.titleLabel.textAlignment = NSTextAlignmentCenter;
    [stack addArrangedSubview:self.titleLabel];

    self.statusLabel = [[UILabel alloc] init];
    self.statusLabel.text = @"Đang chuẩn bị tải dữ liệu từ máy chủ LAN (chỉ tải 1 lần duy nhất)...";
    self.statusLabel.textColor = [UIColor colorWithWhite:0.90 alpha:1.0];
    self.statusLabel.font = [UIFont systemFontOfSize:14.0];
    self.statusLabel.numberOfLines = 0;
    self.statusLabel.textAlignment = NSTextAlignmentCenter;
    [stack addArrangedSubview:self.statusLabel];

    self.urlField = [[UITextField alloc] init];
    self.urlField.text = ReadSavedAssetsUrl(self.docsDir);
    self.urlField.textColor = [UIColor whiteColor];
    self.urlField.backgroundColor = [UIColor colorWithWhite:0.16 alpha:1.0];
    self.urlField.borderStyle = UITextBorderStyleRoundedRect;
    self.urlField.font = [UIFont monospacedSystemFontOfSize:13.0 weight:UIFontWeightRegular];
    self.urlField.keyboardType = UIKeyboardTypeURL;
    self.urlField.autocapitalizationType = UITextAutocapitalizationTypeNone;
    self.urlField.autocorrectionType = UITextAutocorrectionTypeNo;
    self.urlField.returnKeyType = UIReturnKeyGo;
    self.urlField.delegate = self;
    [self.urlField.heightAnchor constraintEqualToConstant:38.0].active = YES;
    [stack addArrangedSubview:self.urlField];

    self.progressView = [[UIProgressView alloc] initWithProgressViewStyle:UIProgressViewStyleDefault];
    self.progressView.progress = 0.0f;
    self.progressView.progressTintColor = [UIColor colorWithRed:0.95 green:0.74 blue:0.24 alpha:1.0];
    self.progressView.trackTintColor = [UIColor colorWithWhite:0.22 alpha:1.0];
    [stack addArrangedSubview:self.progressView];

    self.downloadBtn = [UIButton buttonWithType:UIButtonTypeSystem];
    [self.downloadBtn setTitle:@"Tải & Giải nén dữ liệu (~210 MB)" forState:UIControlStateNormal];
    [self.downloadBtn setTitleColor:[UIColor blackColor] forState:UIControlStateNormal];
    self.downloadBtn.titleLabel.font = [UIFont boldSystemFontOfSize:15.0];
    self.downloadBtn.backgroundColor = [UIColor colorWithRed:0.96 green:0.78 blue:0.28 alpha:1.0];
    self.downloadBtn.layer.cornerRadius = 8.0;
    [self.downloadBtn.heightAnchor constraintEqualToConstant:42.0].active = YES;
    [self.downloadBtn addTarget:self action:@selector(startDownloadTapped) forControlEvents:UIControlEventTouchUpInside];
    [stack addArrangedSubview:self.downloadBtn];

    // Auto-start download shortly after launch so user only has to wait if LAN server is up
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(0.8 * NSEC_PER_SEC)), dispatch_get_main_queue(), ^{
        if (!self.activeTask && !self.finished) {
            [self startDownloadTapped];
        }
    });
}

- (BOOL)textFieldShouldReturn:(UITextField*)textField {
    [textField resignFirstResponder];
    [self startDownloadTapped];
    return YES;
}

- (void)startDownloadTapped {
    [self.urlField resignFirstResponder];
    NSString* urlStr = [self.urlField.text stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]];
    NSURL* url = [NSURL URLWithString:urlStr];
    if (!url || !url.scheme || !url.host) {
        self.statusLabel.text = @"Địa chỉ URL không hợp lệ. Ví dụ: http://192.168.1.222:8097/mu_assets.zip";
        return;
    }
    [[NSUserDefaults standardUserDefaults] setObject:urlStr forKey:kPrefsUrlKey];
    [[NSUserDefaults standardUserDefaults] synchronize];

    [self.activeTask cancel];
    self.downloadBtn.enabled = NO;
    self.downloadBtn.alpha = 0.55;
    self.progressView.progress = 0.0f;
    self.statusLabel.text = [NSString stringWithFormat:@"Đang kết nối tới %@ ...", url.host];

    if (!self.session) {
        NSURLSessionConfiguration* cfg = [NSURLSessionConfiguration defaultSessionConfiguration];
        cfg.timeoutIntervalForRequest = 15.0;
        cfg.timeoutIntervalForResource = 600.0;
        self.session = [NSURLSession sessionWithConfiguration:cfg delegate:self delegateQueue:nil];
    }
    self.activeTask = [self.session downloadTaskWithURL:url];
    [self.activeTask resume];
}

- (void)URLSession:(NSURLSession*)session
      downloadTask:(NSURLSessionDownloadTask*)downloadTask
      didWriteData:(int64_t)bytesWritten
 totalBytesWritten:(int64_t)totalBytesWritten
totalBytesExpectedToWrite:(int64_t)totalBytesExpectedToWrite {
    (void)session; (void)downloadTask; (void)bytesWritten;
    dispatch_async(dispatch_get_main_queue(), ^{
        double gotMB = (double)totalBytesWritten / (1024.0 * 1024.0);
        if (totalBytesExpectedToWrite > 0) {
            double totalMB = (double)totalBytesExpectedToWrite / (1024.0 * 1024.0);
            float frac = (float)((double)totalBytesWritten / (double)totalBytesExpectedToWrite);
            self.progressView.progress = frac;
            self.statusLabel.text = [NSString stringWithFormat:@"Đang tải dữ liệu: %.1f / %.1f MB (%.0f%%)",
                                     gotMB, totalMB, frac * 100.0f];
        } else {
            self.statusLabel.text = [NSString stringWithFormat:@"Đang tải dữ liệu: %.1f MB ...", gotMB];
        }
    });
}

- (void)URLSession:(NSURLSession*)session
      downloadTask:(NSURLSessionDownloadTask*)downloadTask
didFinishDownloadingToURL:(NSURL*)location {
    (void)session; (void)downloadTask;
    NSHTTPURLResponse* http = [downloadTask.response isKindOfClass:[NSHTTPURLResponse class]]
        ? (NSHTTPURLResponse*)downloadTask.response : nil;
    if (http && http.statusCode != 200) {
        dispatch_async(dispatch_get_main_queue(), ^{
            self.activeTask = nil;
            self.downloadBtn.enabled = YES;
            self.downloadBtn.alpha = 1.0;
            self.statusLabel.text = [NSString stringWithFormat:@"Server báo lỗi HTTP %ld. Hãy mở Start-OTA-Server.bat trên PC rồi bấm thử lại!",
                                     (long)http.statusCode];
        });
        return;
    }

    NSString* tmpZip = [NSTemporaryDirectory() stringByAppendingPathComponent:@"mu_assets_download.zip"];
    NSFileManager* fm = [NSFileManager defaultManager];
    [fm removeItemAtPath:tmpZip error:nil];
    NSError* moveErr = nil;
    if (![fm moveItemAtPath:location.path toPath:tmpZip error:&moveErr]) {
        dispatch_async(dispatch_get_main_queue(), ^{
            self.activeTask = nil;
            self.downloadBtn.enabled = YES;
            self.downloadBtn.alpha = 1.0;
            self.statusLabel.text = [NSString stringWithFormat:@"Lỗi lưu file tạm: %@", moveErr.localizedDescription];
        });
        return;
    }

    dispatch_async(dispatch_get_main_queue(), ^{
        self.progressView.progress = 0.0f;
        self.statusLabel.text = @"Tải xong! Đang giải nén vào bộ nhớ máy...";
    });

    NSString* extractErr = nil;
    bool ok = ExtractZipToDirectory(tmpZip, self.docsDir, ^(float frac, NSString* msg) {
        dispatch_async(dispatch_get_main_queue(), ^{
            self.progressView.progress = frac;
            self.statusLabel.text = msg;
        });
    }, &extractErr);

    [fm removeItemAtPath:tmpZip error:nil];

    dispatch_async(dispatch_get_main_queue(), ^{
        self.activeTask = nil;
        if (ok) {
            self.progressView.progress = 1.0f;
            self.statusLabel.text = @"Hoàn tất! Đang vào game MU Online 0.97K...";
            self.succeeded = YES;
            self.finished = YES;
        } else {
            self.downloadBtn.enabled = YES;
            self.downloadBtn.alpha = 1.0;
            self.statusLabel.text = extractErr ?: @"Giải nén thất bại. Vui lòng thử lại.";
        }
    });
}

- (void)URLSession:(NSURLSession*)session task:(NSURLSessionTask*)task didCompleteWithError:(NSError*)error {
    (void)session; (void)task;
    if (!error) return;
    if (error.code == NSURLErrorCancelled) return;
    dispatch_async(dispatch_get_main_queue(), ^{
        self.activeTask = nil;
        self.downloadBtn.enabled = YES;
        self.downloadBtn.alpha = 1.0;
        self.statusLabel.text = [NSString stringWithFormat:
            @"Không tải được (%@).\nHãy chạy Start-OTA-Server.bat trên PC cùng Wi-Fi, kiểm tra IP phía trên rồi bấm thử lại!",
            error.localizedDescription];
    });
}

@end

extern "C" int IOSBootstrap_EnsureAssets(char* outDir, int outDirCapacity) {
    @autoreleasepool {
        NSArray<NSString*>* dirs = NSSearchPathForDirectoriesInDomains(NSDocumentDirectory, NSUserDomainMask, YES);
        NSString* docsDir = dirs.firstObject;
        if (!docsDir || docsDir.length == 0) return 0;

        [[NSFileManager defaultManager] createDirectoryAtPath:docsDir
                                  withIntermediateDirectories:YES
                                                   attributes:nil
                                                        error:nil];

        if (outDir && outDirCapacity > 0) {
            const char* utf8 = docsDir.fileSystemRepresentation;
            std::strncpy(outDir, utf8, static_cast<size_t>(outDirCapacity - 1));
            outDir[outDirCapacity - 1] = '\0';
        }

        if (HasCoreAssets(docsDir)) {
            return 1;
        }

        // If a bundled mu_assets.zip was embedded inside the .app (optional full-IPA build), extract it directly.
        NSString* bundledZip = [[NSBundle mainBundle] pathForResource:@"mu_assets" ofType:@"zip"];
        if (bundledZip && [[NSFileManager defaultManager] fileExistsAtPath:bundledZip]) {
            if (ExtractZipToDirectory(bundledZip, docsDir, nil, nil)) {
                return 1;
            }
        }

        // Show native iOS downloader UI and pump the UIKit run loop until complete.
        UIWindow* win = nil;
        if (@available(iOS 13.0, *)) {
            for (UIScene* scene in [UIApplication sharedApplication].connectedScenes) {
                if ([scene isKindOfClass:[UIWindowScene class]]) {
                    win = [[UIWindow alloc] initWithWindowScene:(UIWindowScene*)scene];
                    break;
                }
            }
        }
        if (!win) {
            win = [[UIWindow alloc] initWithFrame:[UIScreen mainScreen].bounds];
        }
        MuIOSBootstrapVC* vc = [[MuIOSBootstrapVC alloc] init];
        vc.docsDir = docsDir;
        win.rootViewController = vc;
        win.windowLevel = UIWindowLevelAlert + 1;
        [win makeKeyAndVisible];

        while (!vc.finished) {
            [[NSRunLoop currentRunLoop] runMode:NSDefaultRunLoopMode
                                     beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.05]];
        }

        [vc.session invalidateAndCancel];
        win.hidden = YES;
        win.rootViewController = nil;
        return vc.succeeded ? 1 : 0;
    }
}

#endif // TARGET_OS_IOS
