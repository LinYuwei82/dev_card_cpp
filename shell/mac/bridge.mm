// macOS 壳的 JS 桥（M3 从 main.mm 拆出）。
//
// 页面通过 window.webkit.messageHandlers.devcard.postMessage 发来的全部动作
// 都在这里分发：导出/打印转 print_export，更新检查转 updater，关于面板转
// about_panel。文件打开/保存走 native_io 异步通道：对话框仍在主线程弹，
// 整文件读写与 base64 编解码进固定线程池，结果按 request_id 回推
// window.__devcardNativeResult（前端 web/js/native_io.js）。
#import "bridge.h"

#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>

#include <Block.h>

#include <chrono>
#include <string>

#include "../common/native_io_ipc.h"
#include "about_panel.h"
#include "print_export.h"
#include "shell_state.h"
#include "updater.h"

// ---------- native_io 异步 IPC ----------
//
// 请求经 postMessage 进入主线程；模态 NSOpen/SavePanel 也在主线程弹；
// 整文件读写与 base64 编解码进固定线程池，结果统一回到主线程调用
// window.__devcardNativeResult(frame)。request_id 由前端生成并在结果帧原样带回。

static WKWebView* g_native_io_webview = nil;
static NSMutableDictionary<NSString*, NSSavePanel*>* g_native_io_panels = nil;

static devcard::shell::NativeIoRequestRegistry& NativeIoRegistry() {
  static devcard::shell::NativeIoRequestRegistry registry;
  return registry;
}

static devcard::shell::SerialTaskRunner& NativeIoRunner() {
  static devcard::shell::SerialTaskRunner runner(2);
  return runner;
}

// 本工程是 MRC：把 block 交给 std::function 前必须显式 Block_copy，
// 否则 std::function 只保存栈上 block 指针，任务真正执行时已经失效。
struct NativeIoBlock {
  void (^block)(void);

  explicit NativeIoBlock(void (^source)(void)) : block(Block_copy(source)) {}
  NativeIoBlock(const NativeIoBlock& other) : block(Block_copy(other.block)) {}
  NativeIoBlock& operator=(const NativeIoBlock&) = delete;
  ~NativeIoBlock() { Block_release(block); }
  void operator()() const { block(); }
};

static std::string ToStdString(NSString* text) {
  if (text == nil) return {};
  const char* utf8 = text.UTF8String;
  return utf8 == nullptr ? std::string() : std::string(utf8);
}

static double ElapsedMs(std::chrono::steady_clock::time_point from,
                        std::chrono::steady_clock::time_point to) {
  return std::chrono::duration<double, std::milli>(to - from).count();
}

static NSDictionary* NativeIoFrame(NSString* request_id, NSString* op, NSString* status,
                                   NSString* code, NSString* message,
                                   NSDictionary* payload, double queue_ms, double io_ms) {
  NSMutableDictionary* frame = [@{
    @"event" : [NSString stringWithUTF8String:devcard::shell::kNativeIoEvent],
    @"request_id" : request_id ?: @"",
    @"op" : op ?: @"",
    @"status" : status,
    @"code" : code,
    @"timing" : @{@"queue_ms" : @(queue_ms), @"io_ms" : @(io_ms)},
  } mutableCopy];
  if (message.length > 0) frame[@"message"] = message;
  if (payload != nil) frame[@"payload"] = payload;
  return frame;
}

// 序列化在 worker 上完成；主线程只做 evaluateJavaScript。
static void PostNativeIoFrame(NSDictionary* frame) {
  NSData* data = [NSJSONSerialization dataWithJSONObject:frame options:0 error:nil];
  if (data == nil) return;
  NSString* json =
      [[[NSString alloc] initWithData:data encoding:NSUTF8StringEncoding] autorelease];
  if (json == nil) return;
  WKWebView* webview = g_native_io_webview;
  dispatch_async(dispatch_get_main_queue(), ^{
    if (webview == nil) return;
    NSString* script = [NSString
        stringWithFormat:@"window.__devcardNativeResult && window.__devcardNativeResult(%@);",
                         json];
    [webview evaluateJavaScript:script completionHandler:nil];
  });
}

// finish() 同时判定「取消 / 完成」；返回空表示请求已作废，结果必须丢弃。
static void FinishNativeIo(NSString* request_id, NSDictionary* frame) {
  if (!NativeIoRegistry().finish(ToStdString(request_id))) return;
  PostNativeIoFrame(frame);
}

static void FailNativeIo(NSString* request_id, NSString* op, NSString* code,
                         NSString* message) {
  FinishNativeIo(request_id, NativeIoFrame(
                                 request_id, op,
                                 [NSString stringWithUTF8String:
                                               devcard::shell::kNativeIoStatusError],
                                 code, message, nil, 0, 0));
}

// 未登记成功的请求（空/重复 ID）直接回错误帧，不能去 finish 已有的同名请求。
static void RejectNativeIo(NSString* request_id, NSString* op, NSString* code,
                           NSString* message) {
  PostNativeIoFrame(NativeIoFrame(request_id, op,
                                  [NSString stringWithUTF8String:
                                                devcard::shell::kNativeIoStatusError],
                                  code, message, nil, 0, 0));
}

static NSURL* DefaultDownloadsURL(void) {
  NSURL* downloads = [[NSFileManager defaultManager] URLForDirectory:NSDownloadsDirectory
                                                            inDomain:NSUserDomainMask
                                                   appropriateForURL:nil
                                                              create:NO
                                                               error:NULL];
  if (downloads == nil) {
    downloads = [[NSFileManager defaultManager] URLForDirectory:NSDocumentDirectory
                                                       inDomain:NSUserDomainMask
                                              appropriateForURL:nil
                                                         create:NO
                                                          error:NULL];
  }
  return downloads;
}

@implementation DevCardBridge

- (void)userContentController:(WKUserContentController*)controller
      didReceiveScriptMessage:(WKScriptMessage*)message {
  if (![message.body isKindOfClass:[NSDictionary class]]) return;
  NSDictionary* body = (NSDictionary*)message.body;
  NSString* action = body[@"action"];
  if ([action isEqualToString:@"exportPdf"]) {
    [self.printBridge exportPdfNamed:body[@"filename"]];
  } else if ([action isEqualToString:@"print"]) {
    [self.printBridge printCards];
  } else if ([action isEqualToString:@"nativeIo"]) {
    [self handleNativeIoRequest:body];
  } else if ([action isEqualToString:@"cancelNativeIo"]) {
    NSString* request_id =
        [body[@"request_id"] isKindOfClass:[NSString class]] ? body[@"request_id"] : @"";
    [self cancelNativeIo:request_id];
  } else if ([action isEqualToString:@"saveFile"]) {
    // 兼容 1.4.x 旧前端：同步保存通道。新前端走上面的 nativeIo。
    [self saveFileNamed:body[@"filename"]
                  title:body[@"title"]
                 base64:body[@"contentBase64"]];
  } else if ([action isEqualToString:@"pickSavePath"]) {
    // 只让用户选落点，不下发字节：更新包由服务端按这个路径落盘（大文件不转 base64）。
    [self pickSavePathNamed:body[@"filename"] title:body[@"title"]];
  } else if ([action isEqualToString:@"openDataDir"]) {
    NSString* path = body[@"path"];
    if ([path isKindOfClass:[NSString class]] && path.length > 0) {
      [[NSWorkspace sharedWorkspace]
          openURL:[NSURL fileURLWithPath:path isDirectory:YES]];
    }
  } else if ([action isEqualToString:@"openExternal"]) {
    // 版本检查的「下载页」跳转：只放行 http/https，不做任何下载动作。
    NSString* value = body[@"url"];
    NSURL* target = [value isKindOfClass:[NSString class]]
                        ? [NSURL URLWithString:value]
                        : nil;
    NSString* scheme = target.scheme.lowercaseString;
    if (target && ([scheme isEqualToString:@"https"] ||
                   [scheme isEqualToString:@"http"])) {
      [[NSWorkspace sharedWorkspace] openURL:target];
    } else {
      [self notify:@"下载页地址无效" kind:@"error"];
    }
  } else if ([action isEqualToString:@"showAbout"]) {
    // 状态栏版本号点击：与 App 菜单「关于 DevCard」同一个面板。
    [self.aboutHandler showAbout:nil];
  } else if ([action isEqualToString:@"checkForUpdates"]) {
    // 原生更新引擎：前端桥触发 core UpdateEngine 立即检查（与菜单同一入口）。
    if (![self.updaterBridge checkForUpdates]) {
      [self notify:@"更新检查未配置（缺少 SUFeedURL / SUPublicEDKey）" kind:@"error"];
    }
  } else if ([action isEqualToString:@"quit"]) {
    // 【回归 Bug 修复｜请勿改动】页面顶栏「退出」在桌面版等于退出应用。
    // 前端的 el.logout 会先尝试走这条桥；如果这里被删掉，点击「退出」会静默
    // 落回前端的注销分支，停在登录页（历史上已经因此产生两次重复反馈）。
    [NSApp terminate:nil];
  }
}

// ---------- native_io ----------

- (void)handleNativeIoRequest:(NSDictionary*)body {
  g_native_io_webview = self.webView;
  NSString* request_id =
      [body[@"request_id"] isKindOfClass:[NSString class]] ? body[@"request_id"] : @"";
  NSString* op = [body[@"op"] isKindOfClass:[NSString class]] ? body[@"op"] : @"";
  NSDictionary* payload =
      [body[@"payload"] isKindOfClass:[NSDictionary class]] ? body[@"payload"] : @{};
  if (request_id.length == 0 || op.length == 0) {
    RejectNativeIo(request_id, op,
                   [NSString stringWithUTF8String:
                                 devcard::shell::kNativeIoCodeInvalidRequest],
                   @"缺少 request_id 或操作名");
    return;
  }
  auto request = NativeIoRegistry().begin(ToStdString(request_id), ToStdString(op));
  if (!request) {
    RejectNativeIo(request_id, op,
                   [NSString stringWithUTF8String:
                                 devcard::shell::kNativeIoCodeInvalidRequest],
                   @"request_id 重复或已失效");
    return;
  }
  if ([op isEqualToString:@"openFile"]) {
    [self submitOpenFile:request_id payload:payload];
    return;
  }
  if ([op isEqualToString:@"saveFile"]) {
    [self submitSaveFile:request_id payload:payload];
    return;
  }
  FailNativeIo(request_id, op,
               [NSString stringWithUTF8String:devcard::shell::kNativeIoCodeUnknownOp],
               @"未知的 native_io 操作");
}

- (void)cancelNativeIo:(NSString*)request_id {
  if (request_id.length == 0) return;
  NativeIoRegistry().cancel(ToStdString(request_id));
  // 对话框还开着时直接取消面板；工作线程中的请求只标记作废。
  NSSavePanel* panel = g_native_io_panels[request_id];
  if (panel != nil) {
    [g_native_io_panels removeObjectForKey:request_id];
    [panel cancel:nil];
  }
}

- (void)rememberPanel:(NSSavePanel*)panel forRequest:(NSString*)request_id {
  if (g_native_io_panels == nil) {
    g_native_io_panels = [[NSMutableDictionary alloc] init];
  }
  g_native_io_panels[request_id] = panel;
}

- (void)submitOpenFile:(NSString*)request_id payload:(NSDictionary*)payload {
  NSString* filter_name =
      [payload[@"filter_name"] isKindOfClass:[NSString class]] ? payload[@"filter_name"] : @"";
  NSString* filter_spec =
      [payload[@"filter_spec"] isKindOfClass:[NSString class]] ? payload[@"filter_spec"] : @"";
  const BOOL xlsx_only = [filter_spec.lowercaseString containsString:@"xlsx"] ||
                         [filter_name.lowercaseString containsString:@"excel"];

  NSOpenPanel* panel = [NSOpenPanel openPanel];
  panel.canChooseFiles = YES;
  panel.canChooseDirectories = NO;
  panel.allowsMultipleSelection = NO;
  panel.allowsOtherFileTypes = !xlsx_only;
  if (xlsx_only) {
    UTType* xlsx = [UTType typeWithIdentifier:@"org.openxmlformats.spreadsheetml.sheet"];
    if (xlsx != nil) panel.allowedContentTypes = @[ xlsx ];
  }
  panel.directoryURL = DefaultDownloadsURL();
  [self rememberPanel:panel forRequest:request_id];

  const NSString* op = @"openFile";
  void (^done)(NSModalResponse) = ^(NSModalResponse result) {
    [g_native_io_panels removeObjectForKey:request_id];
    if (result != NSModalResponseOK || panel.URL == nil) {
      FinishNativeIo(
          request_id, NativeIoFrame(request_id, (NSString*)op,
                                    [NSString stringWithUTF8String:
                                                  devcard::shell::kNativeIoStatusCanceled],
                                    [NSString stringWithUTF8String:
                                                  devcard::shell::kNativeIoCodeUserCancel],
                                    nil, nil, 0, 0));
      return;
    }
    NSURL* url = panel.URL;
    NSString* key = url.path.stringByStandardizingPath ?: url.path;
    const auto queued_at = std::chrono::steady_clock::now();
    NativeIoRunner().post(ToStdString(key), NativeIoBlock(^{
      @autoreleasepool {
        if (!NativeIoRegistry().is_live(ToStdString(request_id))) {
          NativeIoRegistry().finish(ToStdString(request_id));
          return;
        }
        const auto started_at = std::chrono::steady_clock::now();
        NSNumber* file_size = nil;
        [url getResourceValue:&file_size forKey:NSURLFileSizeKey error:nil];
        if (file_size != nil &&
            file_size.unsignedLongLongValue > 100ULL * 1024 * 1024) {
          FailNativeIo(request_id, (NSString*)op,
                       [NSString stringWithUTF8String:
                                     devcard::shell::kNativeIoCodeFileTooLarge],
                       @"文件超过 100MB 上限");
          return;
        }
        NSData* data = [NSData dataWithContentsOfURL:url options:0 error:nil];
        if (data == nil) {
          FailNativeIo(request_id, (NSString*)op,
                       [NSString stringWithUTF8String:
                                     devcard::shell::kNativeIoCodeReadFailed],
                       @"读取文件失败");
          return;
        }
        NSString* base64 = [data base64EncodedStringWithOptions:0];
        if (base64 == nil) {
          FailNativeIo(request_id, (NSString*)op,
                       [NSString stringWithUTF8String:
                                     devcard::shell::kNativeIoCodeEncodeFailed],
                       @"base64 编码失败");
          return;
        }
        NSDictionary* out = @{
          @"name" : url.lastPathComponent ?: @"",
          @"base64" : base64,
          @"size" : @(data.length),
        };
        FinishNativeIo(
            request_id,
            NativeIoFrame(request_id, (NSString*)op,
                          [NSString stringWithUTF8String:
                                        devcard::shell::kNativeIoStatusOk],
                          [NSString stringWithUTF8String:devcard::shell::kNativeIoCodeOk],
                          nil, out, ElapsedMs(queued_at, started_at),
                          ElapsedMs(started_at, std::chrono::steady_clock::now())));
      }
    }));
  };

  if (self.window != nil) {
    [panel beginSheetModalForWindow:self.window completionHandler:done];
  } else {
    [panel beginWithCompletionHandler:done];
  }
}

- (void)submitSaveFile:(NSString*)request_id payload:(NSDictionary*)payload {
  NSString* filename =
      [payload[@"filename"] isKindOfClass:[NSString class]] ? payload[@"filename"] : @"";
  NSString* title =
      [payload[@"title"] isKindOfClass:[NSString class]] ? payload[@"title"] : @"";
  NSString* base64 =
      [payload[@"base64"] isKindOfClass:[NSString class]] ? payload[@"base64"] : @"";
  if (filename.length == 0) {
    FailNativeIo(request_id, @"saveFile",
                 [NSString stringWithUTF8String:
                               devcard::shell::kNativeIoCodeInvalidRequest],
                 @"缺少文件名");
    return;
  }
  if (base64.length == 0) {
    FailNativeIo(request_id, @"saveFile",
                 [NSString stringWithUTF8String:
                               devcard::shell::kNativeIoCodeDecodeFailed],
                 @"导出内容为空");
    return;
  }

  NSSavePanel* panel = [NSSavePanel savePanel];
  panel.title = title.length > 0 ? title : @"保存文件";
  panel.nameFieldStringValue = filename;
  panel.canCreateDirectories = YES;
  NSString* ext = filename.pathExtension.lowercaseString;
  if (ext.length > 0) {
    UTType* type = [UTType typeWithFilenameExtension:ext];
    if (type != nil) panel.allowedContentTypes = @[ type ];
  }
  panel.directoryURL = DefaultDownloadsURL();
  [self rememberPanel:panel forRequest:request_id];

  const NSString* op = @"saveFile";
  void (^done)(NSModalResponse) = ^(NSModalResponse result) {
    [g_native_io_panels removeObjectForKey:request_id];
    if (result != NSModalResponseOK || panel.URL == nil) {
      FinishNativeIo(
          request_id, NativeIoFrame(request_id, (NSString*)op,
                                    [NSString stringWithUTF8String:
                                                  devcard::shell::kNativeIoStatusCanceled],
                                    [NSString stringWithUTF8String:
                                                  devcard::shell::kNativeIoCodeUserCancel],
                                    nil, nil, 0, 0));
      return;
    }
    NSURL* url = panel.URL;
    NSString* key = url.path.stringByStandardizingPath ?: url.path;
    const auto queued_at = std::chrono::steady_clock::now();
    NativeIoRunner().post(ToStdString(key), NativeIoBlock(^{
      @autoreleasepool {
        if (!NativeIoRegistry().is_live(ToStdString(request_id))) {
          NativeIoRegistry().finish(ToStdString(request_id));
          return;
        }
        const auto started_at = std::chrono::steady_clock::now();
        NSData* data = [[NSData alloc] initWithBase64EncodedString:base64 options:0];
        if (data == nil) {
          FailNativeIo(request_id, (NSString*)op,
                       [NSString stringWithUTF8String:
                                     devcard::shell::kNativeIoCodeDecodeFailed],
                       @"导出内容不是合法的 base64");
          return;
        }
        NSError* error = nil;
        if (![data writeToURL:url options:NSDataWritingAtomic error:&error]) {
          FailNativeIo(request_id, (NSString*)op,
                       [NSString stringWithUTF8String:
                                     devcard::shell::kNativeIoCodeWriteFailed],
                       error.localizedDescription ?: @"写入文件失败");
          [data release];
          return;
        }
        FinishNativeIo(
            request_id,
            NativeIoFrame(request_id, (NSString*)op,
                          [NSString stringWithUTF8String:
                                        devcard::shell::kNativeIoStatusOk],
                          [NSString stringWithUTF8String:devcard::shell::kNativeIoCodeOk],
                          nil, @{@"bytes" : @(data.length)},
                          ElapsedMs(queued_at, started_at),
                          ElapsedMs(started_at, std::chrono::steady_clock::now())));
        [data release];
      }
    }));
  };

  if (self.window != nil) {
    [panel beginSheetModalForWindow:self.window completionHandler:done];
  } else {
    [panel beginWithCompletionHandler:done];
  }
}

// 旧版页面导出 xlsx（设备台账 / 导入模板）统一走这里：内容由页面取好（带会话），
// 壳层只负责「问路径 + 原子写入」。取消时不写任何字节，也不弹提示，
// 只把 cancel 回给页面用于恢复按钮状态。新页面改用上面的 nativeIo 异步通道。
- (void)saveFileNamed:(NSString*)name
                title:(NSString*)title
               base64:(NSString*)base64 {
  NSData* data = base64.length > 0
                     ? [[NSData alloc] initWithBase64EncodedString:base64 options:0]
                     : nil;
  if (data.length == 0) {
    [self finishSave:@"error" path:nil message:@"导出内容为空"];
    [data release];
    return;
  }
  NSString* filename = name.length > 0 ? name : @"设备台账.xlsx";
  NSSavePanel* panel = [NSSavePanel savePanel];
  panel.title = title.length > 0 ? title : @"保存文件";
  panel.nameFieldStringValue = filename;
  panel.canCreateDirectories = YES;
  NSString* ext = filename.pathExtension.lowercaseString;
  if (ext.length > 0) {
    UTType* type = [UTType typeWithFilenameExtension:ext];
    if (type != nil) panel.allowedContentTypes = @[ type ];
  }

  void (^done)(NSModalResponse) = ^(NSModalResponse result) {
    if (result != NSModalResponseOK || panel.URL == nil) {
      [self finishSave:@"cancel" path:nil message:nil];
      [data release];
      return;
    }
    NSURL* url = panel.URL;
    NSError* error = nil;
    if (![data writeToURL:url options:NSDataWritingAtomic error:&error]) {
      [self finishSave:@"error"
                  path:url.path
               message:error.localizedDescription ?: @"无法写入目标文件"];
      [data release];
      return;
    }
    [self finishSave:@"ok" path:url.path message:nil];
    [data release];
  };
  if (self.window != nil) {
    [panel beginSheetModalForWindow:self.window completionHandler:done];
  } else {
    done([panel runModal]);
  }
}

- (void)pickSavePathNamed:(NSString*)name title:(NSString*)title {
  NSSavePanel* panel = [NSSavePanel savePanel];
  panel.title = title.length > 0 ? title : @"保存文件";
  panel.nameFieldStringValue =
      name.length > 0 ? name : @"DevCard-update";
  panel.canCreateDirectories = YES;
  // 默认落在用户的下载目录（符合大多数人的预期）；没有下载目录就退到文稿，
  // 绝不默认写进应用自己的数据目录或临时目录。
  NSString* dir = NSSearchPathForDirectoriesInDomains(
      NSDownloadsDirectory, NSUserDomainMask, YES).firstObject;
  if (dir.length == 0 ||
      ![[NSFileManager defaultManager] fileExistsAtPath:dir]) {
    dir = NSSearchPathForDirectoriesInDomains(
        NSDocumentDirectory, NSUserDomainMask, YES).firstObject;
  }
  if (dir.length > 0) {
    panel.directoryURL = [NSURL fileURLWithPath:dir isDirectory:YES];
  }
  NSString* ext = panel.nameFieldStringValue.pathExtension.lowercaseString;
  if (ext.length > 0) {
    UTType* type = [UTType typeWithFilenameExtension:ext];
    if (type != nil) panel.allowedContentTypes = @[ type ];
  }
  void (^done)(NSModalResponse) = ^(NSModalResponse result) {
    if (result != NSModalResponseOK || panel.URL == nil) {
      [self finishPath:@"cancel" path:nil];
      return;
    }
    [self finishPath:@"ok" path:panel.URL.path];
  };
  if (self.window != nil) {
    [panel beginSheetModalForWindow:self.window completionHandler:done];
  } else {
    done([panel runModal]);
  }
}

- (void)finishPath:(NSString*)status path:(NSString*)path {
  NSMutableDictionary* payload = [NSMutableDictionary dictionary];
  payload[@"status"] = status ?: @"cancel";
  if (path.length > 0) payload[@"path"] = path;
  NSData* data = [NSJSONSerialization dataWithJSONObject:payload options:0 error:nil];
  NSString* json = data != nil
                       ? [[NSString alloc] initWithData:data encoding:NSUTF8StringEncoding]
                       : @"{}";
  NSString* js = [NSString
      stringWithFormat:@"window.__devcardPathPicked && window.__devcardPathPicked(%@);",
                       json];
  [self.webView evaluateJavaScript:js completionHandler:nil];
}

- (void)finishSave:(NSString*)status path:(NSString*)path message:(NSString*)message {
  NSMutableDictionary* payload = [NSMutableDictionary dictionary];
  payload[@"status"] = status ?: @"error";
  if (path.length > 0) payload[@"path"] = path;
  if (message.length > 0) payload[@"message"] = message;
  NSData* data = [NSJSONSerialization dataWithJSONObject:payload options:0 error:nil];
  NSString* json = data != nil
                       ? [[NSString alloc] initWithData:data encoding:NSUTF8StringEncoding]
                       : @"{}";
  NSString* js = [NSString
      stringWithFormat:@"window.__devcardSaveResult && window.__devcardSaveResult(%@);",
                       json];
  [self.webView evaluateJavaScript:js completionHandler:nil];
}

- (void)notify:(NSString*)message kind:(NSString*)kind {
  DevCardNotify(self.webView, message, kind);
}

@end
