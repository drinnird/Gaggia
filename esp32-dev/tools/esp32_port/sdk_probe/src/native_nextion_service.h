#pragma once
// Included by target_profiles.cpp, with the existing service-owned catalog,
// journals, and ProfileApi. No additional storage or controller owner.
#include "native_nextion_link.h"
#include "../../target/OperationalPumpService.h"
#include "../../target/HmiDisplayEdit.h"
#include "../../target/HmiManualSelection.h"
#include "../../target/HmiGraphWire.h"
#include "../../target/StationRejoin.h"
#include "../../target/EnrollmentTransaction.h"
#include "../../target/WifiKeyboard.h"
#include "../../target/ThermalPreferenceApi.h"
#include "../../target/BrewingPreferenceApi.h"
#include "../../target/OnlineProfileService.h"
namespace gaggia::target {
const webbench::ScanSession& operationalWifiScan();
bool operationalWifiReady();
bool operationalWifiDiscoveryReady();
bool startOperationalWifiScan(uint64_t now);
bool startOperationalWifiJoin(uint64_t,uint64_t,size_t,std::string_view,std::string_view);
bool startOperationalManualWifiJoin(uint64_t,std::string_view,std::string_view);
RejoinState operationalWifiJoinState();
void cancelOperationalWifiJoin(uint64_t);
WifiSaveState operationalWifiSaveState();
bool operationalWifiSaveAvailable();
bool requestOperationalWifiSave(uint64_t,bool);
class NativePanelService {
public:
    template<class StopService,class DisplayService>
    void poll(uint64_t now,ProfileApi& api,const ProfileLibrary& bank,
              StopService& stops,DisplayService& prefs,PhaseLimits limits,
              const LiveTelemetry* live,const TraceSummary* summary,
              TraceRead (*readPage)(uint64_t,uint64_t,TracePage&),
              const MaintenanceStoragePermit& permit,webbench::ClockReading clock,ThermalPreferenceApi* thermal=nullptr,BrewingPreferenceService* brewing=nullptr,OnlineProfileService* onlineService=nullptr,bool deferredSaves=false,std::string_view machineLabel={},wizard::OperationalPumpService* pump=nullptr){
        if((page_==26||page_==34||page_==32)&&displayEdit_.context())displayEdit_.refreshIfChanged(now,prefs);
        if(stopOpen_&&!stopPending_&&stops.readable()&&stops.revision()!=stopRevision_){const auto v=stops.value();stopRevision_=stops.revision();stopDraft_=stopField_==StopPreferenceEdit::Time?v.seconds:stopField_==StopPreferenceEdit::Volume?v.volumeMl:v.weightG;}
        if(stopSaveWaiting_&&!stops.pending()){stopSaveWaiting_=false;notice_=stops.lastSave()==JournalResult::Ok||stops.lastSave()==JournalResult::Unchanged?"Saved - select stop again":"Save failed";noticeAt_=now;}
        if(displaySaveWaiting_&&!prefs.pending()){displaySaveWaiting_=false;notice_=prefs.lastSave()==JournalResult::Ok||prefs.lastSave()==JournalResult::Unchanged?"Display saved":"Save failed";noticeAt_=now;}
        if(thermal&&thermalTicket_){ThermalReceipt r{};if(thermal->receipt(thermalTicket_,r)){
            thermalTicket_=0;thermalDraft_=r.snapshot;thermalDirty_=false;thermalNotice_=r.outcome==SettingsOutcome::Applied?"Applied in RAM":"Controller rejected";
        }else if(!thermal->pending()){thermalTicket_=0;thermalDraft_=thermal->snapshot();thermalDirty_=false;thermalNotice_="Read current values";}}
        if(wifiDraftOpen_&&(!live||!live->committed||!displayFresh(now,*live)||live->view.mode!=MachineMode::Idle||!live->switchesReleased||now<wifiDraftAt_||now-wifiDraftAt_>=60000000))clearWifiDraft();
        if(ticket_){SelectionReceipt receipt{};if(api.takeLocalReceipt(receipt)){
            notice_=receipt.ticket==ticket_&&receipt.result==SelectionResult::Applied?"Applied":"Controller rejected";
            noticeAt_=now;ticket_=0;
        }}
        if(rinseTicket_){RinsePanelReply response{};if(rinsePanelReplies().take(response)){
            if(response.ticket==rinseTicket_&&response.accepted){rinseNavigate_=rinseHome_?20:24;}
            else {notice_="Rinse unavailable";noticeAt_=now;}
            rinseTicket_=0;
        }}
        if(replyPending_){if(nativePanelReplies().put(reply_))replyPending_=false;else return;}
        NativePanelRequest r{};if(!nativePanelRequests().take(r))return;
        if(!r.context||!nativePanelPage(r.page)||now<r.at||now-r.at>500000){publish({r.context,r.page,{}});return;}
        const bool changed=r.context!=context_||r.page!=page_;
        if(changed){
            if(onlineService&&online_)onlineService->cancel();
            online_=false;onlineAdvertised_=OnlineView::Empty;
            // Only the deliberate transition from the scan page may retain a
            // password draft. A reset/re-confirmation of page 30 clears it.
            if(r.page!=30||page_!=27||!wifiEntryPending_)clearWifiDraft();
            wifiEntryPending_=false;
            context_=r.context;page_=r.page;catalog_.invalidate();graphId_=0;displayEdit_.close();
            if(page_==21){online_=false;offset_=0;openCatalog(api);}
            if(page_==26||page_==34||page_==32)displayEdit_.open(now,prefs);
            if(page_==31&&thermal){thermalDraft_=thermal->snapshot();thermalDirty_=false;thermalNotice_="Apply when idle";}
            forgetConfirmAt_=0;
            if(page_==27){wifiOffset_=0;wifiToken_=0;wifiNoticeAt_=0;}
            if(page_==22&&stopPending_){stopPending_=false;stopContext_=context_;}
            else if(page_!=22){stopOpen_=false;stopContext_=0;}
        }
        HmiPageWire frame;
        const bool fresh=live&&live->committed&&displayFresh(now,*live);
        const bool idle=fresh&&live->view.mode==MachineMode::Idle&&!popupFrame(live->view).size;
        const bool wifiIdle=idle&&live->switchesReleased;
        if(!wifiIdle)forgetConfirmAt_=0;
        if(!wifiIdle||(wifiDraftAt_&&(now<wifiDraftAt_||now-wifiDraftAt_>=60000000)))clearWifiDraft();
        // Firmware-owned backlight inactivity. Keep UART/page reports alive;
        // do not use the panel deep-sleep timer, which can hide brew/fault state.
        // Only the committed shared preference (not an unsaved draft) applies.
        const auto committed=prefs.value();
        const bool havePrefs=prefs.readable()&&DisplayPreferenceJournal::valid(committed);
        const bool wasBlank=blanked_;
        if(changed||r.component||!idle||!lastInteraction_||now<lastInteraction_)lastInteraction_=now;
        wakeTouch_=wasBlank&&r.component&&!changed;
        blanked_=havePrefs&&committed.sleepMinutes&&idle&&page_==20&&
            now>=lastInteraction_&&now-lastInteraction_>=uint64_t(committed.sleepMinutes)*60000000ULL;
        brightness_=blanked_?0:havePrefs?committed.brightness:80;
        // First mapped touch after blanking only wakes the screen, never
        // selects a recipe or edits a setting. A brew edge or fault wakes it.
        auto navigate=[&](unsigned page){char cmd[24]{};std::snprintf(cmd,sizeof cmd,"page %u",page);frame.command(cmd);frame.command("sendme");};
        auto note=[&](const char* value){notice_=value;noticeAt_=now;};
        auto submit=[&](ProfileResult result,uint32_t ticket){if(result==ProfileResult::Ok&&ticket){ticket_=ticket;note("Waiting for controller");}else note("Selection unavailable");};
        auto requestRinse=[&](bool home){
            if(rinseTicket_||rinseSequence_==UINT32_MAX||!fresh||!live->shotId){note("Rinse unavailable");return;}
            const uint32_t ticket=++rinseSequence_;
            if(!rinsePanelRequests().put({now,live->shotId,ticket,home})){note("Rinse unavailable");return;}
            rinseTicket_=ticket;rinseHome_=home;rinseContext_=context_;rinsePage_=page_;note("Waiting for controller");
        };
        // Reuse the existing maintenance page and its confirmed physical touch.
        // Only the previously advertised session/ticket can authorize a stage.
        if(pump&&pump->active()){
            if(page_!=24){pumpPanelSession_=pumpPanelTicket_=0;navigate(24);publishFrame(frame);return;}
            if(!changed&&!wakeTouch_&&r.component==1&&pumpPanelSession_==pump->sessionId()){
                if(pumpPanelConfirm_)pump->localConfirm(now,pumpPanelSession_,pumpPanelTicket_,r.at);
                else if(!pump->savePending())pump->localCancel();
            }
            if(pump->active()){
                const auto step=pump->snapshot();const bool confirm=pump->awaitingLocal();
                frame=rinseWire(now,live,prefs.readable(),prefs.value());
                char label[41]{};const char* action=pump->restoring()?"Restoring calibration":pump->savePending()?"Saving calibration":confirm?"Confirm ready":step.state==wizard::SequenceState::Running?(step.kind==wizard::StageKind::Prime?"Priming":"Dispensing"):step.state==wizard::SequenceState::AwaitMeasurement?"Measure in WebUI":step.state==wizard::SequenceState::PreviewDone?"Review in WebUI":step.state==wizard::SequenceState::Failed?"Verification failed":"Pump calibration";
                if(step.total&&!pump->savePending()&&!pump->restoring()){
                    const unsigned i=unsigned(std::min(step.index+1,step.total)),n=unsigned(step.total);
                    if(step.state==wizard::SequenceState::Running){
                        if(step.kind!=wizard::StageKind::Prime&&step.expectedMl>0&&step.expectedMl<=9999)
                            std::snprintf(label,sizeof label,"Dispensing %.0f mL %u%%",step.expectedMl,pump->progressPercent());
                        else std::snprintf(label,sizeof label,"%s %u/%u %u%%",action,i,n,pump->progressPercent());
                    }
                    else std::snprintf(label,sizeof label,"%s %u/%u",action,i,n);
                }else std::snprintf(label,sizeof label,"%s",action);
                frame.text(HmiField::RinseStatus,label);
                frame.command(confirm?"rinse.ret.txt=\"Confirm\"":"rinse.ret.txt=\"Cancel\"");
                frame.command(pump->savePending()?"tsw 1,0":"tsw 1,1");
                pumpPanelSession_=pump->sessionId();pumpPanelTicket_=step.ticket;pumpPanelConfirm_=confirm;
                publishFrame(frame);return;
            }
        }
        if(pumpPanelSession_){pumpPanelSession_=pumpPanelTicket_=0;pumpPanelConfirm_=false;
            if(pump){const std::string_view result=pump->outcome();note(result=="saved"?"Calibration saved":result=="restored"?"Calibration restored":result=="verified"?"Verification complete":result=="verification_failed"?"Verification failed":result=="save_failed"?"Calibration save failed":result=="failed"?"Calibration failed":"Calibration cancelled");}
            if(page_==24){frame.command("rinse.ret.txt=\"Return Home\"");navigate(20);publishFrame(frame);return;}}
        // Navigate on a matching controller receipt, never simply on touch.
        if(rinseNavigate_){const auto dest=rinseNavigate_;rinseNavigate_=0;if(context_==rinseContext_&&page_==rinsePage_){navigate(dest);publishFrame(frame);return;}}
        if(fresh&&live->view.mode==MachineMode::Rinse&&live->view.rinse!=RinseState::Disarmed&&page_!=24){navigate(24);publishFrame(frame);return;}
        // Brewing and completion change presentation only. A physical switch
        // edge is still the only way the controller can initiate a shot.
        if(fresh&&live->shotRunning&&page_!=28){clearWifiDraft();stopOpen_=stopPending_=false;displayEdit_.close();navigate(28);publishFrame(frame);return;}
        if(fresh&&!live->shotRunning&&page_==28){navigate(prefs.readable()&&prefs.value().returnHome?20:23);publishFrame(frame);return;}
        const auto c=uint8_t(wakeTouch_?0:r.component);
        if(c&&!changed){
            if(page_==20&&idle){
                if(c==1){navigate(21);}
                else if(c==2){navigate(29);}
                else if(c==3){navigate(33);}
                else if(((c>=5&&c<=6)||c==11||c==12)&&!ticket_){
                    if(stops.readable()){
                        const uint8_t stopId=c>=11?c-6:c;stopField_=static_cast<StopPreferenceEdit::Field>(stopId-4);const auto v=stops.value();
                        stopDraft_=stopId==5?v.volumeMl:v.seconds;stopRevision_=stops.revision();
                        stopOpen_=stopPending_=true;stopOpened_=now;navigate(22);
                    }else note("Stop targets unavailable");
                }
            }else if(page_==21){
                if(c==4){if(onlineService)onlineService->cancel();navigate(20);}
                else if(idle&&!ticket_){
                    if(c==1){if(onlineService)onlineService->cancel();online_=false;offset_=0;openCatalog(api);}
                    else if(c==2){if(!online_&&onlineService)onlineService->cancel();online_=true;catalog_.invalidate();local_={};onlineOffset_=0;onlineAdvertised_=OnlineView::Empty;}
                    else if(online_&&onlineService&&wifiIdle){
                        auto& o=*onlineService;
                        if(c==3){if(o.refresh(now)){onlineOffset_=0;onlineAdvertised_=OnlineView::Empty;}}
                        else if(onlineAdvertised_==o.view()&&onlineAdvertisedOffset_==onlineOffset_){
                            if(o.view()==OnlineView::Catalog){
                                if(c==10&&onlineOffset_>=3)onlineOffset_-=3;
                                else if(c==11&&onlineOffset_+3<o.catalog().count)onlineOffset_+=3;
                                else if(c>=5&&c<=7)o.open(onlineOffset_+c-5,now);
                            }else if(o.view()==OnlineView::Preview&&onlineAdvertisedRevision_==o.previewRevision()){
                                if(c==6&&o.eligible()&&o.preview()){
                                    uint32_t t=0;const auto result=api.submitLocalTemporary(o.preview()->program,o.previewRevision(),t);
                                    submit(result,t);if(result==ProfileResult::Ok&&t){onlineName_=o.preview()->name;onlineRevision_=o.previewRevision();o.cancel();navigate(20);}
                                }else if(c==7)o.backToCatalog();
                            }else if(c==7)o.backToCatalog();
                        }
                    }
                    else if(!online_&&(c==10||c==11)){
                        if(c==10&&offset_>=3)offset_-=3;
                        else if(c==11&&offset_+3<local_.total)offset_+=3;
                        openCatalog(api);
                    }else if(!online_&&c>=5&&c<=7&&size_t(c-5)<local_.count){
                        uint32_t ticket=0;auto result=catalog_.select(api,local_.token,c-5,ticket);submit(result,ticket);navigate(20);
                    }
                }
            }else if(page_==22&&stopOpen_&&stopContext_==context_&&idle&&!ticket_&&now>=stopOpened_&&now-stopOpened_<30000000){
                if(c==9){stopOpen_=false;navigate(20);}
                else if(c>=1&&c<=4){const int delta=c==1?-5:c==2?-1:c==3?1:5;const uint32_t max=stopField_==StopPreferenceEdit::Time?120:200;
                    stopDraft_=uint32_t(std::max<int64_t>(1,std::min<int64_t>(max,int64_t(stopDraft_)+delta)));}
                else if(c==5){uint32_t ticket=0;auto result=api.submitLocalStop(AutoStopMode::None,0,now,ticket);submit(result,ticket);stopOpen_=false;navigate(20);}
                else if(c==6){
                    // Save before arming. Both web and panel use the same
                    // journal and actual maintenance permit; never forge it.
                    const auto saved=deferredSaves?stops.stage({stopRevision_,stopDraft_,stopField_}):stops.edit({stopRevision_,stopDraft_,stopField_},permit);
                    if(deferredSaves&&saved==JournalResult::Ok){stopSaveWaiting_=true;note("Await local save");}
                    else if(saved==JournalResult::Ok||saved==JournalResult::Unchanged){
                        if(stopField_==StopPreferenceEdit::Weight)note("Saved; scale unavailable");
                        else{uint32_t ticket=0;auto result=api.submitLocalStop(stopField_==StopPreferenceEdit::Time?AutoStopMode::Time:AutoStopMode::Volume,stopDraft_,now,ticket);submit(result,ticket);}
                    }else note("Save unavailable");
                    stopOpen_=false;navigate(20);
                }
            }else if(page_==33&&idle){
                if(c==1)navigate(20);
                else if(c==2)navigate(26);
                else if(c==3)navigate(34);
                else if(c==4)navigate(27);
                else if(c==5&&thermal)navigate(31);
                else if(c==6&&brewing)navigate(32);
            }else if((page_==26||page_==34)&&idle){
                const uint8_t mapped=page_==26?((c>=3&&c<=5)||c==7||c==8?c:0):(c==1?7:c==2?1:c==3?2:c==4?8:0);
                if(mapped==7){displayEdit_.close();navigate(33);}
                else if(mapped&&displayEdit_.context()){
                    BenchTouchInput edge{displayEdit_.context(),26,mapped,1};displayEdit_.touch(now,edge,true,prefs,permit,deferredSaves);edge.edge=0;
                    const auto result=displayEdit_.touch(now,edge,true,prefs,permit,deferredSaves);
                    if(mapped==8){if(result.result==BenchTouchResult::Submitted){displaySaveWaiting_=true;note("Await local save");}else note(result.result==BenchTouchResult::Saved?"Saved":"Save unavailable");navigate(33);}
                }
            }else if(page_==31&&thermal){
                if(c==1&&!thermalTicket_)navigate(33);
                else if(wifiIdle&&thermalDraft_.revision&&!thermalTicket_&&!thermal->pending()){
                    if(c==2&&thermalDraft_.value.steamC>110){--thermalDraft_.value.steamC;thermalDirty_=true;}
                    else if(c==3&&thermalDraft_.value.steamC<140){++thermalDraft_.value.steamC;thermalDirty_=true;}
                    else if(c==4){thermalDraft_.value.delta^=1;thermalDirty_=true;}
                    else if(c==5){uint32_t ticket=0;if(thermal->submit(thermalDraft_.revision,thermalDraft_.value,ticket)){thermalTicket_=ticket;thermalNotice_="Waiting for controller";}else{thermalDraft_=thermal->snapshot();thermalDirty_=false;thermalNotice_="Changed elsewhere - review";}}
                }
            }else if(page_==32&&brewing){
                if(c==1)navigate(33);
                else if(c>=6&&c<=8&&idle&&displayEdit_.context()){
                    const uint8_t mapped=c==6?6:c==7?12:8;
                    BenchTouchInput edge{displayEdit_.context(),26,mapped,1};displayEdit_.touch(now,edge,true,prefs,permit,deferredSaves);edge.edge=0;
                    const auto result=displayEdit_.touch(now,edge,true,prefs,permit,deferredSaves);
                    if(c==8){if(result.result==BenchTouchResult::Submitted){displaySaveWaiting_=true;note("Await local save");}else note(result.result==BenchTouchResult::Saved?"Saved":"Save unavailable");navigate(33);}
                }
                else if(wifiIdle&&brewing->revision()&&!brewing->pending()){
                    auto v=brewing->value();
                    if(c==2){v.prefill^=1;brewing->submit(bank,brewing->revision(),bank.generation(),v,now);}
                    else if(c==3&&live->selectedId&&!live->selectedManual){v.id=live->selectedId;v.recipeRevision=live->selectedRevision;brewing->submit(bank,brewing->revision(),bank.generation(),v,now);}
                }
            }else if(page_==27){
                const auto& scan=operationalWifiScan();
                const auto join=operationalWifiJoinState();
                const bool joining=join==RejoinState::Connecting||join==RejoinState::Restoring;
                if(c==11){if(joining)cancelOperationalWifiJoin(now);navigate(33);}
                else if(c>=1&&c<=3&&wifiIdle&&!joining&&wifiToken_==scan.token()){
                    const auto* row=scan.row(wifiToken_,wifiOffset_+c-1);
                    if(row&&row->supported){
                        clearWifiDraft();wifiName_=row->label;wifiSsid_=row->ssid;wifiSsidSize_=row->size;
                        wifiDraftToken_=wifiToken_;wifiDraftIndex_=wifiOffset_+c-1;wifiDraftAt_=now;wifiDraftOpen_=wifiEntryPending_=true;navigate(30);
                    }
                }
                else if(c==10&&wifiIdle&&!joining){wifiJoinRejected_=false;wifiOffset_=0;wifiToken_=0;if(!startOperationalWifiScan(now))wifiNoticeAt_=now;else wifiNoticeAt_=0;}
                else if(c==12&&wifiToken_==scan.token()&&wifiOffset_>=3)wifiOffset_-=3;
                else if(c==13&&wifiToken_==scan.token()&&wifiOffset_+3<scan.count())wifiOffset_+=3;
                else if(c==15&&wifiIdle&&!joining){forgetConfirmAt_=0;if(!requestOperationalWifiSave(now,false))wifiNoticeAt_=now;}
                else if(c==16&&wifiIdle&&!joining&&operationalWifiSaveAvailable()){
                    if(forgetConfirmAt_&&now>=forgetConfirmAt_&&now-forgetConfirmAt_<10000000){forgetConfirmAt_=0;if(!requestOperationalWifiSave(now,true))wifiNoticeAt_=now;}
                    else forgetConfirmAt_=now;
                }else if(c==17&&wifiIdle&&!joining&&operationalWifiDiscoveryReady()){
                    clearWifiDraft();wifiManual_=wifiSsidEntry_=true;wifiDraftOpen_=wifiEntryPending_=true;wifiDraftAt_=now;forgetConfirmAt_=0;navigate(30);
                }
            }else if(page_==30){
                if(c==1){clearWifiDraft();navigate(27);}
                else if(wifiIdle&&wifiDraftOpen_){
                    if(c==2){if(wifiSsidEntry_){if(wifiSsidSize_)wifiSsid_[--wifiSsidSize_]=0;}else if(wifiLength_)wifiPassword_[--wifiLength_]=0;wifiDraftAt_=now;}
                    else if(c==3){wifiUpper_=!wifiUpper_;wifiDraftAt_=now;}
                    else if(c==4){wifiSymbols_=!wifiSymbols_;wifiDraftAt_=now;}
                    else if(c==5){
                        if(wifiSsidEntry_){if(wifiSsidSize_){wifiSsidEntry_=false;wifiDraftAt_=now;}}
                        else{const bool accepted=wifiManual_?startOperationalManualWifiJoin(now,{wifiSsid_.data(),wifiSsidSize_},{wifiPassword_.data(),wifiLength_}):startOperationalWifiJoin(now,wifiDraftToken_,wifiDraftIndex_,{wifiSsid_.data(),wifiSsidSize_},{wifiPassword_.data(),wifiLength_});
                        clearWifiDraft();wifiJoinRejected_=!accepted;navigate(27);}
                    }else if(const char key=wifiKeyboardKey(c,wifiUpper_,wifiSymbols_);key){
                        if(wifiSsidEntry_&&wifiSsidSize_<32)wifiSsid_[wifiSsidSize_++]=key;
                        else if(!wifiSsidEntry_&&wifiLength_<wifiPassword_.size())wifiPassword_[wifiLength_++]=key;
                        wifiDraftAt_=now;
                    }
                }
            }else if(page_==29){
                if(c==5)navigate(20);
                else if(c==4&&idle&&!ticket_){uint32_t ticket=0;
                    auto result=r.manualMode<=1?submitHmiManual(api,{r.manualMode==1,r.target,r.restriction},limits,ticket):ProfileResult::Invalid;
                    submit(result,ticket);navigate(20);
                }
            }else if(page_==23){
                if(c==2&&!rinseTicket_)navigate(20);
                else if(c==1&&idle&&summary&&summary->id==live->shotId&&!live->shotRunning&&(summary->end==ShotEnd::ProfileComplete||summary->end==ShotEnd::SwitchReleased))requestRinse(false);
            }else if(page_==24&&c==1&&!rinseTicket_&&fresh){
                if(live->view.rinse==RinseState::Prepared)requestRinse(true);
                else if(live->view.rinse==RinseState::Disarmed&&live->view.mode==MachineMode::Idle)navigate(20);
            }
        }
        if(frame.size){publishFrame(frame);return;}
        // The latest committed controller snapshot is the only live source.
        if(page_==20){LiveTelemetry empty{};const auto& s=live?*live:empty;std::string_view name;
            if(s.selectedManual)name="Manual brew";
            else if(s.selectedId){const auto* rec=bank.find(s.selectedId);if(rec&&rec->revision==s.selectedRevision)name={rec->name.bytes.data(),rec->name.size};}
            else if(s.selectedRevision&&!s.temporaryConsumed)name=s.selectedRevision==onlineRevision_?std::string_view(onlineName_.bytes.data(),onlineName_.size):std::string_view("Temporary profile");
            else name="Select profile";
            frame=homeWire(now,s,s.idleTarget,0.5f,name,prefs.readable(),prefs.value(),clock,stops.readable(),stops.value(),false);
            const bool volumeArmed=fresh&&idle&&s.armedStopMode==AutoStopMode::Volume&&s.armedStopValue;
            const bool timeArmed=fresh&&idle&&s.armedStopMode==AutoStopMode::Time&&s.armedStopValue;
            if(volumeArmed)frame.integer(HmiField::VolumeTarget,s.armedStopValue," mL");else frame.text(HmiField::VolumeTarget,"--");
            if(timeArmed)frame.integer(HmiField::TimeTarget,s.armedStopValue," s");else frame.text(HmiField::TimeTarget,"--");
            frame.command(volumeArmed?"volume.bco=8648":"volume.bco=6437");
            frame.command(volumeArmed?"volume.pco=61342":"volume.pco=33971");
            frame.command(volumeArmed?"volume.font=5":"volume.font=2");
            frame.command(timeArmed?"time.bco=8648":"time.bco=6437");
            frame.command(timeArmed?"time.pco=61342":"time.pco=33971");
            frame.command(timeArmed?"time.font=5":"time.font=2");
            frame.command(volumeArmed?"vollabel.bco=8648":"vollabel.bco=6437");
            frame.command(volumeArmed?"vollabel.pco=61342":"vollabel.pco=33971");
            frame.command(timeArmed?"timlabel.bco=8648":"timlabel.bco=6437");
            frame.command(timeArmed?"timlabel.pco=61342":"timlabel.pco=33971");
            if(idle&&(stops.pending()||prefs.pending()))frame.text(HmiField::Status,"Await local save");
            else if(idle&&notice_&&now>=noticeAt_&&now-noticeAt_<3000000)frame.text(HmiField::Status,notice_);
        }else if(page_==21){
            if(!online_&&local_.generation!=api.localGeneration())openCatalog(api);
            frame=localWire(local_);
            if(online_){
                frame={};onlineAdvertised_=onlineService?onlineService->view():OnlineView::Empty;onlineAdvertisedOffset_=onlineOffset_;onlineAdvertisedRevision_=0;
                const char* status="Refresh to browse";std::array<char,41> pageText{};
                std::array<std::array<char,41>,3> rows{};
                if(!onlineService||!onlineService->available())status="TLS trust bundle unavailable";
                else if(!onlineService->eligible())status="Requires idle, WiFi and synced clock";
                else switch(onlineService->view()){
                    case OnlineView::FetchingCatalog:status="Fetching catalog";break;
                    case OnlineView::FetchingRecipe:status="Fetching profile";break;
                    case OnlineView::Catalog:{const auto& cat=onlineService->catalog();status=cat.count?"Select to preview":"No supported files";
                        for(size_t i=0;i<3&&onlineOffset_+i<cat.count;++i){const auto& n=cat.rows[onlineOffset_+i].name;const auto label=control::displayAlias({n.bytes.data(),n.size});std::snprintf(rows[i].data(),rows[i].size(),"%u %.32s",unsigned(onlineOffset_+i+1),label.data());}
                        if(cat.count)std::snprintf(pageText.data(),pageText.size(),"%u / %u",unsigned(onlineOffset_/3+1),unsigned((cat.count+2)/3));
                        break;}
                    case OnlineView::Preview:{const auto* r=onlineService->preview();if(r){const auto label=control::displayAlias({r->name.bytes.data(),r->name.size});std::snprintf(rows[0].data(),rows[0].size(),"%.32s",label.data());std::snprintf(rows[1].data(),rows[1].size(),"Use once");std::snprintf(rows[2].data(),rows[2].size(),"Back");onlineAdvertisedRevision_=onlineService->previewRevision();status="Native preview; not saved";}break;}
                    case OnlineView::Failed:status="Download failed";std::snprintf(rows[2].data(),rows[2].size(),"Back");break;
                    case OnlineView::Incompatible:status="Profile not compatible";std::snprintf(rows[2].data(),rows[2].size(),"Back");break;
                    default:break;
                }
                for(size_t i=0;i<3;++i)frame.text(static_cast<HmiField>(size_t(HmiField::LocalRow0)+i),rows[i].data());
                frame.text(HmiField::LocalPage,pageText.data());frame.integer(HmiField::LocalToken,onlineAdvertisedRevision_);frame.text(HmiField::OnlineStatus,status);
            }else if(onlineService)frame.text(HmiField::OnlineStatus,"");
        }else if(page_==22){
            if(!stopOpen_||!idle||now<stopOpened_||now-stopOpened_>=30000000){stopOpen_=false;navigate(20);}
            else frame=stopEditWire(unsigned(stopField_),stopDraft_);
        }else if(page_==33){frame.command(thermal?"tsw 5,1":"tsw 5,0");frame.command(brewing?"tsw 6,1":"tsw 6,0");}
        else if(page_==26){frame=displayWire(prefs.readable(),displayEdit_.context()?displayEdit_.draft():prefs.value());}
        else if(page_==34){const auto p=displayEdit_.context()?displayEdit_.draft():prefs.value();constexpr const char* zones[]={"UTC","Pacific","Mountain","Central","Eastern","London","Paris","Tokyo","Sydney"};const bool valid=prefs.readable()&&DisplayPreferenceJournal::valid(p);frame.text(HmiField::DateZone,valid?zones[p.zone]:"");frame.text(HmiField::DateFormat,valid?(p.hour12?"12-hour":"24-hour"):"");}
        else if(page_==31){
            if(!thermal){navigate(33);}else{
                if(!thermalTicket_&&(!thermalDirty_||thermalDraft_.revision!=thermal->snapshot().revision)){thermalDraft_=thermal->snapshot();thermalDirty_=false;}
                if(thermalDraft_.revision){frame.integer(HmiField::SteamTarget,thermalDraft_.value.steamC," C");frame.text(HmiField::BrewDelta,thermalDraft_.value.delta?"On":"Off");}
                else{frame.text(HmiField::SteamTarget,"");frame.text(HmiField::BrewDelta,"");}
                frame.text(HmiField::ThermalStatus,thermalTicket_?"Waiting for controller":thermalDirty_?"Unsaved draft":thermalNotice_&&std::string_view(thermalNotice_)=="Controller rejected"?thermalNotice_:thermal->durable()?"":thermalNotice_?thermalNotice_:"Unavailable");
                frame.command(wifiIdle&&thermalDraft_.revision&&!thermalTicket_&&!thermal->pending()?"tsw 5,1":"tsw 5,0");
            }
        }
        else if(page_==32){
            if(!brewing){navigate(33);}else{
                const auto v=brewing->value();const auto* record=bank.find(v.id);
                const bool valid=record&&record->revision==v.recipeRevision;
                const auto alias=valid?control::displayAlias({record->name.bytes.data(),record->name.size}):control::displayAlias("Choose startup profile");
                frame.text(HmiField::StartupProfile,alias.data());frame.text(HmiField::BasketPrefill,v.prefill?"On":"Off");
                frame.text(HmiField::BrewingStatus,brewing->pending()?"Waiting for controller":!valid?"Startup profile changed":brewing->fallback()?"Factory fallback":brewing->durable()?"":"RAM - not stored");
                const auto p=displayEdit_.context()?displayEdit_.draft():prefs.value();
                const bool displayValid=prefs.readable()&&DisplayPreferenceJournal::valid(p);
                frame.text(HmiField::BrewReturn,displayValid?(p.returnHome?"On":"Off"):"");frame.text(HmiField::BrewTimer,displayValid?(p.shotTimer?"On":"Off"):"");
                frame.command(wifiIdle&&brewing->revision()&&!brewing->pending()?"tsw 2,1":"tsw 2,0");
                frame.command(wifiIdle&&brewing->revision()&&!brewing->pending()&&live->selectedId&&!live->selectedManual?"tsw 3,1":"tsw 3,0");
            }
        }
        else if(page_==23){frame=summaryWire(summary);appendGraph(frame,summary,readPage);}
        else if(page_==24){frame=rinseWire(now,live,prefs.readable(),prefs.value());frame.command("rinse.ret.txt=\"Return Home\"");if(rinseTicket_)frame.command("tsw 1,0");}
        else if(page_==28){LiveTelemetry empty{};frame=extractionWire(now,live?*live:empty,prefs.readable(),prefs.value());appendGraph(frame,summary,readPage);}
        else if(page_==27){
            const auto& scan=operationalWifiScan();
            if(wifiToken_!=scan.token()){wifiOffset_=0;wifiToken_=scan.token();}
            const auto join=operationalWifiJoinState();
            const char* status=join==RejoinState::Connecting?"Connecting - session only":join==RejoinState::Restoring?"Restoring previous network":join==RejoinState::Failed?"Network recovery required":wifiJoinRejected_?"Join unavailable - rescan":!operationalWifiDiscoveryReady()?"Local commissioning required":wifiNoticeAt_&&now>=wifiNoticeAt_&&now-wifiNoticeAt_<3000000?"Scan unavailable":scan.state()==webbench::ScanState::Empty?(join==RejoinState::Connected?"Connected - not saved":join==RejoinState::Restored?"Previous network restored":"Tap refresh to scan"):"";
            const auto saving=operationalWifiSaveState();
            if(forgetConfirmAt_&&now>=forgetConfirmAt_&&now-forgetConfirmAt_<10000000)status="Tap Forget again to confirm";
            else if(saving!=WifiSaveState::Idle&&saving!=WifiSaveState::Unavailable)status=wifiSaveLabel(saving);
            frame=wifiWire(scan,wifiOffset_,status);if(!machineLabel.empty())frame.text(HmiField::MachineNameLabel,machineLabel);
            frame.command(wifiIdle&&operationalWifiSaveAvailable()&&saving!=WifiSaveState::Saved&&join==RejoinState::Connected?"tsw 15,1":"tsw 15,0");
            frame.command(wifiIdle&&operationalWifiSaveAvailable()&&join!=RejoinState::Connecting&&join!=RejoinState::Restoring?"tsw 16,1":"tsw 16,0");
            frame.command(wifiIdle&&operationalWifiDiscoveryReady()&&join!=RejoinState::Connecting&&join!=RejoinState::Restoring?"tsw 17,1":"tsw 17,0");
        }
        else if(page_==30){
            if(!wifiDraftOpen_||!wifiIdle){clearWifiDraft();navigate(27);}
            else{
                const auto alias=control::displayAlias({wifiSsid_.data(),wifiSsidSize_});
                frame.text(HmiField::WifiDraftName,wifiManual_?alias.data():wifiName_.data());
                frame.integer(HmiField::WifiDraftMask,wifiSsidEntry_?wifiSsidSize_:wifiLength_," characters");
                frame.text(HmiField::WifiDraftStatus,wifiSsidEntry_?"Enter network name, then Next":"Join, then Save network");
                // Never echo the password, even in a diagnostic frame.
                frame.command((wifiSsidEntry_?wifiSsidSize_>0:wifiLength_>=8)&&operationalWifiDiscoveryReady()?"tsw 5,1":"tsw 5,0");
                frame.command(wifiSymbols_?"symbols.val=1":"symbols.val=0");
                frame.command(wifiUpper_?"upper.val=1":"upper.val=0");
            }
        }
        // Manual sliders and their labels are local HMI values; read them only
        // on Done. No arbitrary string, web request, or direct GPIO command.
        publishFrame(frame);
    }
private:
    uint64_t pumpPanelSession_=0,pumpPanelTicket_=0;bool pumpPanelConfirm_=false;
    ThermalSnapshot thermalDraft_{};bool thermalDirty_=false;uint32_t thermalTicket_=0;const char* thermalNotice_=nullptr;
    void clearWifiDraft(){volatile char* p=wifiPassword_.data();for(size_t i=0;i<wifiPassword_.size();++i)p[i]=0;wifiLength_=0;wifiName_={};wifiSsid_={};wifiSsidSize_=0;wifiDraftToken_=0;wifiDraftIndex_=0;wifiDraftAt_=0;wifiEntryPending_=wifiDraftOpen_=wifiUpper_=wifiSymbols_=wifiManual_=wifiSsidEntry_=false;}
    std::array<char,63> wifiPassword_{};std::array<char,33> wifiName_{},wifiSsid_{};size_t wifiLength_=0,wifiSsidSize_=0,wifiDraftIndex_=0;uint64_t wifiDraftToken_=0;bool wifiEntryPending_=false,wifiJoinRejected_=false;uint64_t wifiDraftAt_=0;bool wifiDraftOpen_=false,wifiUpper_=false,wifiSymbols_=false,wifiManual_=false,wifiSsidEntry_=false;
    // dim is volatile: the shared device journal remains the only durable
    // owner. Reissue it with each fresh frame to recover from panel resets.
    static constexpr size_t BacklightReserve=12;
    void publishFrame(HmiPageWire& frame){
        if(frame.ok){
            char command[16]{};
            const int n=std::snprintf(command,sizeof command,"dim=%u",unsigned(brightness_));
            if(n>0&&size_t(n)+3<=frame.bytes.size()-frame.size)frame.command(command);
        }
        publish({context_,page_,frame});
    }
    void publish(NativePanelReply r){reply_=r;replyPending_=!nativePanelReplies().put(r);}
    void openCatalog(ProfileApi& api){if(catalog_.open(api,offset_,local_)!=ProfileResult::Ok){offset_=0;if(catalog_.open(api,0,local_)!=ProfileResult::Ok)local_={};}}
    void appendGraph(HmiPageWire& frame,const TraceSummary* s,TraceRead(*readPage)(uint64_t,uint64_t,TracePage&)){
        using namespace gaggia::host::lcd_preview;
        if(!s||!s->id||!readPage||!frame.ok)return;
        const uint64_t time=s->end!=ShotEnd::Running&&s->elapsedUs?s->elapsedUs-1:s->elapsedUs;
        const uint64_t start=pageStart(time);
        if(graphId_!=s->id||graphWindow_!=start||cursor_<s->discarded){
            if(!frame.command("fill 23,39,272,120,0"))return;
            graphId_=s->id;graphWindow_=start;cursor_=s->discarded;
        }
        if(cursor_>=s->discarded+s->count)return;
        TracePage p{};
        // Bounded catch-up for a completed shot or a new 30-second window.
        // No duplicate trace recorder; skipped old points emit no commands.
        for(unsigned i=0;i<4&&cursor_<s->discarded+s->count;++i){
            const uint64_t first=cursor_==s->discarded?cursor_:cursor_-1;
            if(readPage(s->id,first,p)!=TraceRead::Ok)return;
            if(p.count&&p.points[p.count-1].elapsedUs<start){cursor_=p.first+p.count;continue;}
            auto b=graphWire(p,s->id,cursor_,start,0x0f);
            if(!b.wire.ok||b.next<=cursor_||frame.bytes.size()-frame.size<BacklightReserve||b.wire.size>frame.bytes.size()-frame.size-BacklightReserve)return;
            for(size_t j=0;j<b.wire.size;++j)frame.bytes[frame.size++]=b.wire.bytes[j];
            cursor_=b.next;
        }
    }
    bool stopSaveWaiting_=false,displaySaveWaiting_=false;
    NativePanelReply reply_{};HmiLocalCatalog catalog_;LocalProfilePage local_{};HmiDisplayEdit displayEdit_;
    uint32_t context_=0,stopContext_=0,stopRevision_=0,stopDraft_=0,ticket_=0;
    uint32_t rinseSequence_=0,rinseTicket_=0,rinseContext_=0;uint8_t rinsePage_=0,rinseNavigate_=0;bool rinseHome_=false;
    uint64_t wifiToken_=0,wifiNoticeAt_=0;size_t wifiOffset_=0;
    ProfileName onlineName_{};uint32_t onlineRevision_=0,onlineAdvertisedRevision_=0;size_t onlineOffset_=0,onlineAdvertisedOffset_=0;OnlineView onlineAdvertised_=OnlineView::Empty;
    uint8_t page_=0;size_t offset_=0;bool online_=false,replyPending_=false,stopOpen_=false,stopPending_=false;
    StopPreferenceEdit::Field stopField_=StopPreferenceEdit::Weight;
    uint64_t lastInteraction_=0;uint32_t brightness_=80;bool blanked_=false,wakeTouch_=false;
    uint64_t stopOpened_=0,noticeAt_=0,graphId_=0,graphWindow_=0,cursor_=0;const char* notice_=nullptr;
    uint64_t forgetConfirmAt_=0;
};
}
