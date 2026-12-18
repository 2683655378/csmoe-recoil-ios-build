//
//  NewGameViewController.m
//  xash3d-ios
//
//  Created by 小白白 on 2019/5/13.
//  Modified for Linux code-generated UI (no compiled storyboard).
//

#import "NewGameViewController.h"

#include "launcherdialog.h"

#import "../util/TGAlib.h"

typedef struct gamemode_s
{
	const char *name;
	const char *code;
} gamemode_t;

gamemode_t g_GameModes[] = {
	{ "Original", "none" },
	{ "DeathMatch", "dm" },
	{ "TeamDeathMatch", "tdm" },
	{ "ZombieMod1", "zb1" },
	{ "ZombieMod2", "zb2" },
	{ "ZombieModHero", "zb3" },
	{ "ZombieScenario", "zbs" },
	{ "GunDeath", "gd" },
	{ "ZombieBaseBuilder", "zbb" }
};

@interface GameModeViewDelegateAndDataSource : NSObject<UIPickerViewDelegate, UIPickerViewDataSource>

@end

@implementation GameModeViewDelegateAndDataSource

- (NSInteger)numberOfComponentsInPickerView:(UIPickerView *)pickerView
{
	return 1;
}

- (NSInteger)pickerView:(UIPickerView *)pickerView numberOfRowsInComponent:(NSInteger)component
{
	return sizeof(g_GameModes)/sizeof(gamemode_t);
}

- (NSString *)pickerView:(UIPickerView *)pickerView
				 titleForRow:(NSInteger)row forComponent:(NSInteger)component
{
	return [NSString stringWithUTF8String:g_GameModes[row].name];
}

- (void)pickerView:(UIPickerView *)pickerView didSelectRow:
(NSInteger)row inComponent:(NSInteger)component
{
	//...
}

@end

@interface NewGameViewController()
@property(strong) GameModeViewDelegateAndDataSource *m_pGameModeDelegate;
@end

@implementation NewGameViewController

- (void)viewDidLoad {
	[super viewDidLoad];

	/* ---- 代码生成 UI（替代 NewGameStoryboard，Linux 无 ibtool） ---- */
	self.view.backgroundColor = [UIColor whiteColor];

	// 游戏模式选择器
	UIPickerView *picker = [[UIPickerView alloc] initWithFrame:CGRectZero];
	picker.translatesAutoresizingMaskIntoConstraints = NO;
	GameModeViewDelegateAndDataSource *p = [[GameModeViewDelegateAndDataSource alloc] init];
	picker.delegate = p;
	picker.dataSource = p;
	self.m_pGameModeDelegate = p;
	self.GameplayPickerView = picker;
	[self.view addSubview:picker];

	// 参数输入框（默认与 storyboard 一致）
	UITextField *argsInput = [[UITextField alloc] initWithFrame:CGRectZero];
	argsInput.translatesAutoresizingMaskIntoConstraints = NO;
	argsInput.borderStyle = UITextBorderStyleRoundedRect;
	argsInput.textAlignment = NSTextAlignmentCenter;
	argsInput.font = [UIFont systemFontOfSize:14];
	argsInput.keyboardType = UIKeyboardTypeAlphabet;
	argsInput.autocorrectionType = UITextAutocorrectionTypeNo;
	argsInput.spellCheckingType = UITextSpellCheckingTypeNo;
	argsInput.returnKeyType = UIReturnKeyDone;
	self.ArgsInput = argsInput;
	[self.view addSubview:argsInput];
	[self loadSettings];

	// 开始游戏按钮
	UIButton *startBtn = [UIButton buttonWithType:UIButtonTypeSystem];
	startBtn.translatesAutoresizingMaskIntoConstraints = NO;
	[startBtn setTitle:@"               < Start New Game >               " forState:UIControlStateNormal];
	[startBtn setTitleColor:[UIColor systemPinkColor] forState:UIControlStateNormal];
	[startBtn addTarget:self action:@selector(StartGameButtonActivated:) forControlEvents:UIControlEventTouchUpInside];
	self.StartGameButton = startBtn;
	[self.view addSubview:startBtn];

	// Auto Layout（对应 storyboard 布局：picker 在上，输入框中间，按钮底部）
	UILayoutGuide *safe = self.view.safeAreaLayoutGuide;
	[NSLayoutConstraint activateConstraints:@[
		[picker.centerXAnchor constraintEqualToAnchor:self.view.centerXAnchor],
		[picker.widthAnchor constraintEqualToConstant:320],
		[picker.heightAnchor constraintEqualToConstant:60],
		[argsInput.leadingAnchor constraintEqualToAnchor:safe.leadingAnchor constant:20],
		[argsInput.trailingAnchor constraintEqualToAnchor:safe.trailingAnchor constant:-20],
		[argsInput.topAnchor constraintEqualToAnchor:picker.bottomAnchor constant:16],
		[startBtn.leadingAnchor constraintEqualToAnchor:safe.leadingAnchor constant:20],
		[startBtn.trailingAnchor constraintEqualToAnchor:safe.trailingAnchor constant:-20],
		[startBtn.topAnchor constraintEqualToAnchor:argsInput.bottomAnchor constant:16],
		[startBtn.heightAnchor constraintEqualToConstant:44],
		[startBtn.bottomAnchor constraintEqualToAnchor:safe.bottomAnchor constant:-20],
	]];

	/* ---- 地图预览缩略图（原 storyboard 默认隐藏，仅防御性加载） ---- */
	@autoreleasepool {
		NSString *imagePath = [[NSBundle mainBundle] pathForResource:@"maps/random_cso" ofType:@"tga"];
		if (imagePath) {
			tImageTGA *tga = tgaLoad([imagePath UTF8String]);
			if (tga && tga->imageData) {
				CGColorSpaceRef colorSpace = CGColorSpaceCreateDeviceRGB();
				CGContextRef contextRef = CGBitmapContextCreate(tga->imageData, tga->width, tga->height, 8, 4 * tga->width, colorSpace, kCGImageAlphaPremultipliedLast);
				if (contextRef) {
					CGImageRef cgImage2 = CGBitmapContextCreateImage(contextRef);
					if (cgImage2) {
						UIImage *mapImage = [UIImage imageWithCGImage:cgImage2 scale:1.0 orientation:UIImageOrientationDownMirrored];
						[self.MapButton setBackgroundImage:mapImage forState:UIControlStateNormal];
						CGImageRelease(cgImage2);
					}
					CGContextRelease(contextRef);
				}
				CGColorSpaceRelease(colorSpace);
				tgaDestroy(tga);
			}
		}
	}
}

- (IBAction)StartGameButtonActivated:(UIButton *)sender {
	
	[self saveSettings];
	
	NSArray *argv = [ _ArgsInput.text componentsSeparatedByString:@" " ];
	
	size_t count = [argv count];
	char *arg1 = "arg1";
	g_pszArgv = calloc( count + 2, sizeof( char* ) );
	g_pszArgv[0] = arg1;
	for( int i = 0; i < count; i++ )
	{
		g_pszArgv[i + 1] = strdup( [argv[i] UTF8String] );
	}
	g_iArgc = (int)count + 1;
	g_pszArgv[count + 1] = 0;
	
	g_iStartGameStatus = XGS_START;
	
}

- (void) loadSettings
{
	NSString *savestr = [[NSUserDefaults standardUserDefaults] objectForKey:@"argsKey"];
	
	if( !savestr || ![savestr length] )
		savestr = @"-dev 5 -log -game csmoe";
	
	[_ArgsInput setText:savestr];
}

- (void) saveSettings
{
	[[NSUserDefaults standardUserDefaults] setObject:[_ArgsInput text] forKey:@"argsKey"];
	[[NSUserDefaults standardUserDefaults] synchronize];
}


/*
#pragma mark - Navigation

// In a storyboard-based application, you will often want to do a little preparation before navigation
- (void)prepareForSegue:(UIStoryboardSegue *)segue sender:(id)sender {
    // Get the new view controller using [segue destinationViewController].
    // Pass the selected object to the new view controller.
}
*/

@end
