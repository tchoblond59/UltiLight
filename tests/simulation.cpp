#include "Dimmer.h"
#include "I2cBusManager.h"
#include <Wire.h>

int main()
{
	I2cHealth health;
	health.record(2, UINT32_MAX-499);
	assert(!health.ready(499) && health.ready(500));
	for (int n=2; n<=70000; ++n)
	{
		health.record(2, tick);
		assert(health.delayMs() == (n<=3?1000:n<=10?5000:n<=30?15000:60000));
	}
	assert(health.errors==70000 && health.incidents==1 && health.age(tick)==65535);
	health.record(0, tick);
	health.record(3, tick);
	assert(health.incidents==2 && health.delayMs()==1000);
	assert(health.age(65534000)==65534 && health.age(10)==65534);
	health.record(0, 10);
	assert(health.age(10)==0);

	Dimmer a,b;
	a.init(0x3e,10,0,50);
	b.init(0x3f,20,32,51);
	a.update(); b.update();
	assert(Wire.calls==2 && Wire.writes==0);
	a.reportI2cStatus(true);
	assert(sent[0].data=="OK e=0" && sent[3].data=="LFFFFFFFFFFFFFFFF");
	tick=15000;
	Wire.result[0x3e]=Wire.result[0x3f]=2;
	a.update(); b.update();
	assert(Wire.calls==4 && Wire.writes==0 && Wire.resets==0);
	a.reportI2cStatus();
	assert(sent[4].data=="ERR c=2 e=1" && sent[5].data=="D000000010000000102000F");
	a.setLevel(0,75);
	a.update(); a.reportPendingLevels(75);
	assert(sent.size()==8 && Wire.calls==4);
	tick+=1000;
	a.update(); b.update();
	a.reportPendingLevels(75);
	assert(sent.size()==8 && Wire.calls==6);
	tick+=1000;
	Wire.result[0x3e]=0;
	a.update(); b.update();
	assert(Wire.address==0x3f);
	a.reportPendingLevels(75);
	assert(sent.back().data=="75" && sent.back().type==V_PERCENTAGE);
	a.reportI2cStatus(true);
	assert(sent.back().data=="L4BFFFFFF4BFFFFFF");
	assert(sent[sent.size()-4].data=="OK e=2");
	const size_t recovered = sent.size();
	assert(sent[sent.size()-3].data=="D0000000200000001000000");
	tick+=60000;
	a.update(); a.reportI2cStatus();
	assert(sent.size()==recovered+1 && sent.back().data=="H00");
	Wire.result[0x3e]=Wire.result[0x3f]=5;
	tick+=15000;
	a.update(); b.update();
	assert(Wire.resets==1 && dimmerBus.recoveries==1);
	clockHeld=true;
	tick+=60000;
	a.update();
	assert(Wire.resets==2 && dimmerBus.recoveries==1);
	clockHeld=false;
	Wire.result[0x3e]=0;
	tick+=60000;
	a.setMinValue(0,20);
	a.disableDimmerTime(0);
	a.setLevel(0,0,false,true);
	a.update();
	assert(Wire.bytes.size()==2 && Wire.bytes[0]==0x80 && Wire.bytes[1]==100);
	a.reportPendingLevels(75);
	assert(sent.back().data=="0");
	const int writes=Wire.writes;
	a.setMinValue(0,25);
	a.update();
	assert(Wire.writes==writes);
	a.setLevel(0,50);
	a.update();
	assert(Wire.bytes[1]==50);
	a.enableDimmerTime(0);
	a.setLevel(0,52);
	tick+=100;
	a.update();
	assert(Wire.bytes[1]==49);
	tick+=100;
	a.update();
	assert(Wire.bytes[1]==48);

	b.setDimmerDelay(3,255);
	b.setMinValue(3,12);
	b.setMaxValue(3,95);
	b.disableDimmerTime(3);
	sent.clear();
	MyMessage request(23,V_TEXT);
	b.reportSnapshot(request.set("Rbad"));
	a.reportSnapshot(request.set("R012345ABCDEF"));
	assert(sent.empty());
	b.reportSnapshot(request);
	assert(sent.size()==1 && sent[0].sensor==23 && sent[0].type==V_TEXT);
	assert(sent[0].data=="S012345ABCDEFFF0C5F00");

	// Configuration writes and stable operation never repeat the diagnostic counters.
	sent.clear();
	tick=UINT32_MAX-20000;
	Dimmer quiet;
	quiet.init(0x3e,10,0,50);
	quiet.update();
	quiet.reportI2cStatus(true);
	sent.clear();
	for (int i=0; i<3; ++i)
	{
		MyMessage setting(31,V_VAR2);
		quiet.handleConfigMsg(setting.set(30),30);
		tick+=2000;
		quiet.reportI2cStatus();
	}
	assert(sent.size()==3 && sent.back().sensor==31);
	tick+=60000;
	quiet.reportI2cStatus(false,false);
	assert(sent.size()==3);
	quiet.reportI2cStatus();
	assert(sent.size()==4 && sent.back().type==V_VAR4 && sent.back().data=="H00");
	tick+=299999;
	quiet.reportI2cStatus();
	assert(sent.size()==4);
	++tick;
	quiet.reportI2cStatus();
	assert(sent.size()==5 && sent.back().data=="H00");
	Wire.result[0x3e]=2;
	quiet.update();
	quiet.reportI2cStatus(false,false);
	assert(sent.size()==9 && sent[5].data=="ERR c=2 e=1");
	tick+=60000;
	quiet.update();
	quiet.reportI2cStatus();
	assert(sent.size()==9);
	Wire.result[0x3e]=0;
	tick+=6000;
	quiet.update();
	quiet.reportI2cStatus();
	assert(sent.size()==13 && sent[9].data=="OK e=2");
}
