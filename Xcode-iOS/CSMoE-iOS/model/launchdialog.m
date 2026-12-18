/*
 launchdialog.m - iOS lauch dialog
 Copyright (C) 2016 mittorn
 
 This program is free software: you can redistribute it and/or modify
 it under the terms of the GNU General Public License as published by
 the Free Software Foundation, either version 3 of the License, or
 (at your option) any later version.
 
 This program is distributed in the hope that it will be useful,
 but WITHOUT ANY WARRANTY; without even the implied warranty of
 MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 GNU General Public License for more details.
 */

#import <Foundation/Foundation.h>
#import <UIKit/UIKit.h>
#include <sys/stat.h>
#include "launcherdialog.h"

#import "../controller/MainViewController.h"
#import "../controller/NewGameViewController.h"
#import "../controller/TutorViewController.h"

#include <SDL_hints.h>

char *g_szLibrarySuffix = NULL;
float g_iOSVer;

enum XashGameStatus_e g_iStartGameStatus = XGS_WAITING;

void IOS_StartBackgroundTask()
{
	/**/
}

const char *IOS_GetDocsDir()
{
	static const char *dir = nil;
	
	if( dir )
		return dir;
	
	NSArray *paths = NSSearchPathForDirectoriesInDomains(NSDocumentDirectory, NSUserDomainMask, YES);
	NSString *documentsDirctory = [paths objectAtIndex:0];
	[[NSFileManager defaultManager] createDirectoryAtPath:documentsDirctory withIntermediateDirectories:YES attributes:nil error:nil];
	
	dir = [documentsDirctory fileSystemRepresentation];
	// NSLog(@"IOS_GetDocsDir: %s", dir);
	
	return dir;
}

const char *IOS_GetBundleDir()
{
	NSString *path = [[NSBundle mainBundle] bundlePath];
	
	static char c_path[256];
	strcpy(c_path, [[path stringByAppendingPathComponent:@"/CSMoE-Full"] UTF8String]);
	
	//NSLog(@"IOS_GetBundleDir: %s", c_path);
	
	return c_path;
}

// ---- 崩溃日志：把信号 + 栈回溯写到 Documents/csmoe_crashlog.txt ----
#include <signal.h>
#include <execinfo.h>
#include <dlfcn.h>
#include <time.h>

static char g_szCrashLogPath[512] = "/tmp/csmoe_crashlog.txt";

static void IOS_CrashHandler( int sig )
{
	FILE *f = fopen( g_szCrashLogPath, "a" );
	if( f )
	{
		fprintf( f, "\n=== CRASH signal=%d (%s) at %ld ===\n", sig, strsignal( sig ), (long)time( NULL ) );
		void *bt[96];
		int n = backtrace( bt, 96 );
		for( int i = 0; i < n; i++ )
		{
			Dl_info info;
			memset( &info, 0, sizeof( info ) );
			unsigned long off = 0;
			const char *mod = "?";
			if( dladdr( bt[i], &info ) && info.dli_fbase )
			{
				off = (unsigned long)( (uintptr_t)bt[i] - (uintptr_t)info.dli_fbase );
				if( info.dli_fname )
				{
					const char *p = strrchr( info.dli_fname, '/' );
					mod = p ? p + 1 : info.dli_fname;
				}
			}
			fprintf( f, "#%02d %s+0x%lx\n", i, mod, off );
		}
		fflush( f );
		fclose( f );
	}

	signal( sig, SIG_DFL );
	raise( sig );
}

static void IOS_InstallCrashLog( void )
{
	const char *docs = IOS_GetDocsDir();
	if( docs )
		snprintf( g_szCrashLogPath, sizeof( g_szCrashLogPath ), "%s/csmoe_crashlog.txt", docs );

	FILE *f = fopen( g_szCrashLogPath, "a" );
	if( f )
	{
		struct tm *lt;
		time_t now = time( NULL );
		lt = localtime( &now );
		fprintf( f, "\n=== 启动 %04d-%02d-%02d %02d:%02d:%02d (%ld) ===\n",
			lt->tm_year + 1900, lt->tm_mon + 1, lt->tm_mday,
			lt->tm_hour, lt->tm_min, lt->tm_sec, (long)now );
		fflush( f );
		fclose( f );
	}

	signal( SIGSEGV, IOS_CrashHandler );
	signal( SIGBUS, IOS_CrashHandler );
	signal( SIGILL, IOS_CrashHandler );
	signal( SIGFPE, IOS_CrashHandler );
	signal( SIGABRT, IOS_CrashHandler );
}

BOOL IOS_IsResourcesReady()
{
	NSString *doc = [NSString stringWithUTF8String:IOS_GetDocsDir()];
	NSString *bundle = [NSString stringWithUTF8String:IOS_GetBundleDir()];
	
	NSFileManager *fileManager = [NSFileManager defaultManager];
	return 	([fileManager fileExistsAtPath:[doc stringByAppendingPathComponent:@"csmoe"]] || [fileManager fileExistsAtPath:[bundle stringByAppendingPathComponent:@"csmoe"]]) &&
			([fileManager fileExistsAtPath:[doc stringByAppendingPathComponent:@"cstrike"]] || [fileManager fileExistsAtPath:[bundle stringByAppendingPathComponent:@"cstrike"]]) &&
			([fileManager fileExistsAtPath:[doc stringByAppendingPathComponent:@"valve"]] || [fileManager fileExistsAtPath:[bundle stringByAppendingPathComponent:@"valve"]]);
}

/* Welcome 页（复刻 MainStoryboard 的 Welcome 场景，避免依赖 ibtool 编译 storyboard） */
@interface WelcomeViewController : UIViewController
@end

@implementation WelcomeViewController
- (void)viewDidLoad
{
	[super viewDidLoad];
	self.view.backgroundColor = [UIColor whiteColor];

	UIImageView *imageView = [[UIImageView alloc] initWithImage:[UIImage imageNamed:@"Launch.png"]];
	imageView.contentMode = UIViewContentModeScaleAspectFit;
	imageView.translatesAutoresizingMaskIntoConstraints = NO;
	[self.view addSubview:imageView];

	UIButton *tutorButton = [UIButton buttonWithType:UIButtonTypeSystem];
	[tutorButton setTitle:@"< Tutor >" forState:UIControlStateNormal];
	tutorButton.translatesAutoresizingMaskIntoConstraints = NO;
	[tutorButton addTarget:self action:@selector(showTutor:) forControlEvents:UIControlEventTouchUpInside];
	[self.view addSubview:tutorButton];

	[NSLayoutConstraint activateConstraints:@[
		[imageView.centerXAnchor constraintEqualToAnchor:self.view.centerXAnchor],
		[imageView.centerYAnchor constraintEqualToAnchor:self.view.centerYAnchor],
		[imageView.widthAnchor constraintEqualToConstant:256],
		[imageView.heightAnchor constraintEqualToConstant:256],
		[tutorButton.centerXAnchor constraintEqualToAnchor:self.view.centerXAnchor],
		[tutorButton.bottomAnchor constraintEqualToAnchor:self.view.bottomAnchor constant:-50],
	]];

	// ---- 上次崩溃栈直接显示在欢迎页上（方便截图回传，不用取 Documents 里的文件） ----
	NSString *crashPath = [NSString stringWithUTF8String:g_szCrashLogPath];
	NSString *crashTxt = [NSString stringWithContentsOfFile:crashPath encoding:NSUTF8StringEncoding error:nil];
	if( crashTxt.length > 0 )
	{
		UITextView *tv = [[UITextView alloc] initWithFrame:CGRectZero];
		tv.translatesAutoresizingMaskIntoConstraints = NO;
		tv.editable = NO;
		tv.font = [UIFont fontWithName:@"Menlo" size:11.0];
		tv.backgroundColor = [UIColor colorWithWhite:0.08 alpha:0.92];
		tv.textColor = [UIColor colorWithRed:0.85 green:0.95 blue:0.85 alpha:1.0];
		tv.text = [NSString stringWithFormat:@"csmoe_crashlog.txt（上次运行日志）\n\n%@", crashTxt];
		[self.view addSubview:tv];

		UIButton *clearBtn = [UIButton buttonWithType:UIButtonTypeSystem];
		[clearBtn setTitle:@"清除日志" forState:UIControlStateNormal];
		clearBtn.translatesAutoresizingMaskIntoConstraints = NO;
		[clearBtn addTarget:self action:@selector(clearCrashLog:) forControlEvents:UIControlEventTouchUpInside];
		[self.view addSubview:clearBtn];

		[NSLayoutConstraint activateConstraints:@[
			[tv.leadingAnchor constraintEqualToAnchor:self.view.leadingAnchor constant:12],
			[tv.trailingAnchor constraintEqualToAnchor:self.view.trailingAnchor constant:-12],
			[tv.topAnchor constraintEqualToAnchor:self.view.topAnchor constant:60],
			[tv.bottomAnchor constraintEqualToAnchor:clearBtn.topAnchor constant:-8],
			[clearBtn.trailingAnchor constraintEqualToAnchor:self.view.trailingAnchor constant:-16],
			[clearBtn.bottomAnchor constraintEqualToAnchor:self.view.bottomAnchor constant:-16],
		]];
	}
}

- (void)clearCrashLog:(id)sender
{
	[[NSFileManager defaultManager] removeItemAtPath:[NSString stringWithUTF8String:g_szCrashLogPath] error:nil];
	[self.view.subviews enumerateObjectsUsingBlock:^(UIView *v, NSUInteger i, BOOL *stop){
		if( [v isKindOfClass:[UITextView class]] ) [v removeFromSuperview];
	}];
}

- (void)showTutor:(id)sender
{
	TutorViewController *tutor = [[TutorViewController alloc] init];
	[self presentViewController:tutor animated:YES completion:nil];
}
@end

void IOS_PrepareView()
{
	UIWindow *window = [[UIWindow alloc] initWithFrame:[[UIScreen mainScreen] bounds]];

	MainTabBarController *tabBar = [[MainTabBarController alloc] init];

	UIViewController *welcomeVC = [[WelcomeViewController alloc] init];
	UIViewController *newGameVC = [[NewGameViewController alloc] init];

	/* 对应 MainStoryboard 的 tabBarItem：Welcome=系统星标，New Game=文字标题 */
	welcomeVC.tabBarItem = [[UITabBarItem alloc] initWithTabBarSystemItem:UITabBarSystemItemTopRated tag:0];
	newGameVC.tabBarItem = [[UITabBarItem alloc] initWithTitle:@"New Game" image:nil tag:1];

	tabBar.viewControllers = @[welcomeVC, newGameVC];

	[window setRootViewController:tabBar];
	[window makeKeyAndVisible];
}

void IOS_SetDefaultArgs()
{
	static char *args[64] = { "xash", "-dev", "5", "-log", "-game", "csmoe"};
	
	g_pszArgv = args;
	g_iArgc = 6;
}

void IOS_LaunchDialog( void )
{
	IOS_InstallCrashLog();	// 先装崩溃日志钩子，之后任何段错误都会留下栈回溯
	NSString *ver = [[UIDevice currentDevice] systemVersion];
	g_iOSVer = [ver floatValue];
	NSLog(@"System Version is %@",ver);
	
	if(g_iStartGameStatus == XGS_WAITING)
	{
		IOS_PrepareView();
	}
	else
	{
		IOS_SetDefaultArgs();
	}

	// wating for starting
	@autoreleasepool {
		while( g_iStartGameStatus == XGS_WAITING ) {
			[[NSRunLoop currentRunLoop] runMode:NSDefaultRunLoopMode beforeDate:[NSDate distantFuture]];
		}
	}
	
	// iOS Settings...
	SDL_SetHint(SDL_HINT_IOS_HIDE_HOME_INDICATOR, "2");
	
	// return back to xash3d
}

char *IOS_GetUDID( void )
{
	static char udid[256];
	NSString *id = [[[UIDevice currentDevice]identifierForVendor] UUIDString];
	strncpy( udid, [id UTF8String], 255 );
	return udid;
}

void IOS_Log(const char *text)
{
	NSLog(@"Xash: %@", [NSString stringWithUTF8String:text]);
}
