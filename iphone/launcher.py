"""Adapt a clean PS2Apple checkout for local Final Mix installs."""
from pathlib import Path
import sys

def replace(file, before, after):
    src = file.read_text()
    if src.count(before) != 1:
        raise ValueError(f'Unexpected source in {file.name}')
    file.write_text(src.replace(before, after))

def configure(backend):
    ui = backend/'ios'
    picker = ui/'PS2DiscPicker.m'
    replace(picker, '@implementation PS2DiscPicker\n', '''static NSURL *localDisc(void) {
    NSURL *url = [NSFileManager.defaultManager URLsForDirectory:NSDocumentDirectory inDomains:NSUserDomainMask].firstObject;
    url = [url URLByAppendingPathComponent:@"kh1.iso"];
    if (![NSFileManager.defaultManager fileExistsAtPath:url.path]) return nil;
    [url setResourceValue:@YES forKey:NSURLIsExcludedFromBackupKey error:nil];
    return url;
}

@implementation PS2DiscPicker
''')
    replace(picker, 'return [NSUserDefaults.standardUserDefaults objectForKey:DiscBookmarkKey] != nil;',
            'return localDisc() || [NSUserDefaults.standardUserDefaults objectForKey:DiscBookmarkKey] != nil;')
    replace(picker, '    NSData *bookmark = [NSUserDefaults', '''    NSURL *local = localDisc();
    if (local) { PS2OpenDisc(local, completion); return; }
    NSData *bookmark = [NSUserDefaults''')
    replace(ui/'PS2Launcher.m', '        while (!controller.wantsPlay)', '''        if ([NSProcessInfo.processInfo.arguments containsObject:@"-play"]) [controller play];
        while (!controller.wantsPlay)''')
    (ui/'Beach.h').write_bytes(Path(__file__).with_name('Beach.h').read_bytes())
    home = ui/'PS2LauncherHome.h'
    source = home.read_text()
    home.write_text(source[:source.index('    UIColor *ink =')] + '''    UIView *page = KHBeach(owner.view, play, discStatus, summary);
    UIButton *settings = [UIButton buttonWithType:UIButtonTypeSystem];
    [settings setImage:[UIImage systemImageNamed:@"gearshape.fill"] forState:UIControlStateNormal];
    settings.accessibilityLabel = @"Settings";
    settings.tintColor = PS2HomeColor(0x183750);
    settings.translatesAutoresizingMaskIntoConstraints = NO;
    [settings addTarget:owner action:settingsAction forControlEvents:UIControlEventTouchUpInside];
    [page addSubview:settings];
    [NSLayoutConstraint activateConstraints:@[
        [settings.trailingAnchor constraintEqualToAnchor:page.safeAreaLayoutGuide.trailingAnchor constant:-8],
        [settings.topAnchor constraintEqualToAnchor:page.safeAreaLayoutGuide.topAnchor constant:8],
        [settings.heightAnchor constraintEqualToConstant:48],
        [settings.widthAnchor constraintEqualToConstant:48]
    ]];
    return page;
}
''')
    replace(home,'#pragma once','#pragma once\n#import "Beach.h"')
    launcher = ui/'PS2Launcher.m'
    replace(launcher, '#import "PS2AppleUI.h"', '#import "PS2AppleUI.h"\n#import <GameController/GameController.h>')
    replace(launcher, '    self.pads = pads;', '''    self.pads = pads;
    if (!samePads) [self refreshSummary];''')
    replace(launcher, '    NSString *fps = [self value:', '''    if (self.pads.count) {
        self.summary.text = @"Ⓑ Attack    Ⓐ Jump    Ⓧ Evade    Ⓨ Action";
        return;
    }
    NSString *fps = [self value:''')
    replace(launcher, '    [self makeSettingsPage];', '''    [self makeSettingsPage];
    __weak PS2Launcher *menu = self;
    self.startWatch = [NSTimer scheduledTimerWithTimeInterval:.05 repeats:YES block:^(NSTimer *timer) {
        PS2Launcher *screen = menu;
        if (!screen || screen.wantsPlay) { [timer invalidate]; return; }
        BOOL down = NO;
        for (GCController *gc in GCController.controllers) {
            GCExtendedGamepad *p = gc.extendedGamepad;
            down |= p.buttonMenu.isPressed || p.buttonB.isPressed;
        }
        if (down && !screen.startHeld && !screen.catalogView.hidden && !screen.presentedViewController)
            [screen play];
        screen.startHeld = down;
    }];''')
    replace(launcher, '@property(nonatomic, strong) NSTimer *controllerTimer;', '''@property(nonatomic) BOOL startHeld;
@property(nonatomic, strong) NSTimer *startWatch;
@property(nonatomic, strong) NSTimer *controllerTimer;''')
    replace(launcher, '[launcher.controllerTimer invalidate];','[launcher.startWatch invalidate];\n        [launcher.controllerTimer invalidate];')

if __name__ == '__main__':
    configure(Path(sys.argv[1]))
