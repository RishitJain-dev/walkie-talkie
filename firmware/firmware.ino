#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include "driver/i2s_std.h"

#define PIN_PTT      1
#define PIN_LED      2
#define PIN_MIC_SCK  4
#define PIN_MIC_WS   5
#define PIN_MIC_SD   6
#define PIN_AMP_BCLK 7
#define PIN_VOL_UP   10
#define PIN_VOL_DN   11
#define PIN_AMP_LRC  15
#define PIN_AMP_DIN  16
#define PIN_AMP_SD   17

#define MIC_RATE     24000
#define AUDIO_RATE   8000
#define DECIM        (MIC_RATE / AUDIO_RATE)
#define FRAME        120
#define MAGIC        0xA7
#define WIFI_CH      6
#define LONG_RANGE   false
#define MIC_SHIFT    4
#define RB_SIZE      4096
#define RB_MASK      (RB_SIZE - 1)
#define PREBUF       (FRAME * 4)
#define MAXBUF       (FRAME * 20)
#define RX_HOLD_MS   300

struct __attribute__((packed)) Packet {
  uint8_t magic;
  uint8_t seq;
  int16_t s[FRAME];
};

static const uint8_t BCAST[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
static const uint16_t VOL_TABLE[11] = {0, 16, 32, 64, 96, 128, 176, 224, 256, 320, 384};

i2s_chan_handle_t rxChan = NULL;
i2s_chan_handle_t txChan = NULL;

volatile uint32_t rbHead = 0;
volatile uint32_t rbTail = 0;
int16_t rb[RB_SIZE];

volatile bool transmitting = false;
volatile uint32_t lastRx = 0;
bool playing = false;
uint8_t seqNo = 0;
int volume = 6;

int32_t dcX = 0;
int32_t dcY = 0;

uint32_t lastVolUp = 0;
uint32_t lastVolDn = 0;
bool prevVolUp = false;
bool prevVolDn = false;

Packet txPkt;
int32_t micRaw[FRAME * DECIM];
int16_t outBuf[FRAME];

static inline int16_t clamp16(int32_t v) {
  if (v > 32767) return 32767;
  if (v < -32768) return -32768;
  return (int16_t)v;
}

void onRecv(const esp_now_recv_info_t *info, const uint8_t *data, int len) {
  if (len != sizeof(Packet)) return;
  if (data[0] != MAGIC) return;
  if (transmitting) return;
  Packet p;
  memcpy(&p, data, sizeof(Packet));
  uint32_t h = rbHead;
  uint32_t t = rbTail;
  for (int i = 0; i < FRAME; i++) {
    if ((h - t) >= RB_SIZE - 1) break;
    rb[h & RB_MASK] = p.s[i];
    h++;
  }
  rbHead = h;
  lastRx = millis();
}

void setupMic() {
  i2s_chan_config_t cc = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
  cc.dma_desc_num = 6;
  cc.dma_frame_num = FRAME * DECIM;
  i2s_new_channel(&cc, NULL, &rxChan);
  i2s_std_config_t sc = {
    .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(MIC_RATE),
    .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_MONO),
    .gpio_cfg = {
      .mclk = I2S_GPIO_UNUSED,
      .bclk = (gpio_num_t)PIN_MIC_SCK,
      .ws = (gpio_num_t)PIN_MIC_WS,
      .dout = I2S_GPIO_UNUSED,
      .din = (gpio_num_t)PIN_MIC_SD,
      .invert_flags = {
        .mclk_inv = false,
        .bclk_inv = false,
        .ws_inv = false,
      },
    },
  };
  sc.slot_cfg.slot_mask = I2S_STD_SLOT_LEFT;
  i2s_channel_init_std_mode(rxChan, &sc);
}

void setupAmp() {
  i2s_chan_config_t cc = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_1, I2S_ROLE_MASTER);
  cc.dma_desc_num = 6;
  cc.dma_frame_num = FRAME;
  i2s_new_channel(&cc, &txChan, NULL);
  i2s_std_config_t sc = {
    .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(AUDIO_RATE),
    .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_MONO),
    .gpio_cfg = {
      .mclk = I2S_GPIO_UNUSED,
      .bclk = (gpio_num_t)PIN_AMP_BCLK,
      .ws = (gpio_num_t)PIN_AMP_LRC,
      .dout = (gpio_num_t)PIN_AMP_DIN,
      .din = I2S_GPIO_UNUSED,
      .invert_flags = {
        .mclk_inv = false,
        .bclk_inv = false,
        .ws_inv = false,
      },
    },
  };
  sc.slot_cfg.slot_mask = I2S_STD_SLOT_BOTH;
  i2s_channel_init_std_mode(txChan, &sc);
  i2s_channel_enable(txChan);
}

void setupRadio() {
  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  esp_wifi_set_ps(WIFI_PS_NONE);
  if (LONG_RANGE) {
    esp_wifi_set_protocol(WIFI_IF_STA, WIFI_PROTOCOL_LR);
  }
  esp_wifi_set_channel(WIFI_CH, WIFI_SECOND_CHAN_NONE);
  esp_wifi_set_max_tx_power(68);
  esp_now_init();
  esp_now_register_recv_cb(onRecv);
  esp_now_peer_info_t peer = {};
  memcpy(peer.peer_addr, BCAST, 6);
  peer.channel = 0;
  peer.ifidx = WIFI_IF_STA;
  peer.encrypt = false;
  esp_now_add_peer(&peer);
}

void startTx() {
  transmitting = true;
  digitalWrite(PIN_AMP_SD, LOW);
  playing = false;
  rbTail = rbHead;
  dcX = 0;
  dcY = 0;
  i2s_channel_enable(rxChan);
  size_t br;
  for (int i = 0; i < 3; i++) {
    i2s_channel_read(rxChan, micRaw, sizeof(micRaw), &br, portMAX_DELAY);
  }
}

void stopTx() {
  i2s_channel_disable(rxChan);
  rbTail = rbHead;
  transmitting = false;
}

void txFrame() {
  size_t br = 0;
  i2s_channel_read(rxChan, micRaw, sizeof(micRaw), &br, portMAX_DELAY);
  int n = br / sizeof(int32_t);
  if (n < FRAME * DECIM) return;
  for (int i = 0; i < FRAME; i++) {
    int32_t acc = 0;
    for (int k = 0; k < DECIM; k++) {
      int32_t x = micRaw[i * DECIM + k] >> 8;
      int32_t y = x - dcX + ((dcY * 252) >> 8);
      dcX = x;
      dcY = y;
      acc += y;
    }
    acc /= DECIM;
    txPkt.s[i] = clamp16(acc >> MIC_SHIFT);
  }
  txPkt.magic = MAGIC;
  txPkt.seq = seqNo++;
  esp_now_send(BCAST, (uint8_t *)&txPkt, sizeof(Packet));
}

void rxFrame() {
  uint32_t h = rbHead;
  uint32_t t = rbTail;
  uint32_t avail = h - t;
  if (avail > MAXBUF) {
    t = h - PREBUF;
    rbTail = t;
    avail = PREBUF;
  }
  if (!playing && avail >= PREBUF) playing = true;
  if (playing && avail >= FRAME) {
    uint16_t g = VOL_TABLE[volume];
    for (int i = 0; i < FRAME; i++) {
      int32_t s = rb[t & RB_MASK];
      t++;
      outBuf[i] = clamp16((s * g) >> 8);
    }
    rbTail = t;
  } else {
    if (playing) playing = false;
    memset(outBuf, 0, sizeof(outBuf));
  }
  bool active = (millis() - lastRx) < RX_HOLD_MS;
  digitalWrite(PIN_AMP_SD, active ? HIGH : LOW);
  size_t bw;
  i2s_channel_write(txChan, outBuf, sizeof(outBuf), &bw, portMAX_DELAY);
}

void handleButtons() {
  uint32_t now = millis();
  bool up = digitalRead(PIN_VOL_UP) == LOW;
  bool dn = digitalRead(PIN_VOL_DN) == LOW;
  if (up && !prevVolUp && (now - lastVolUp) > 150) {
    if (volume < 10) volume++;
    lastVolUp = now;
  }
  if (dn && !prevVolDn && (now - lastVolDn) > 150) {
    if (volume > 0) volume--;
    lastVolDn = now;
  }
  prevVolUp = up;
  prevVolDn = dn;
}

void updateLed() {
  if (transmitting) {
    digitalWrite(PIN_LED, HIGH);
  } else if ((millis() - lastRx) < RX_HOLD_MS) {
    digitalWrite(PIN_LED, (millis() / 100) % 2);
  } else {
    digitalWrite(PIN_LED, (millis() % 3000) < 30);
  }
}

void setup() {
  pinMode(PIN_PTT, INPUT_PULLUP);
  pinMode(PIN_VOL_UP, INPUT_PULLUP);
  pinMode(PIN_VOL_DN, INPUT_PULLUP);
  pinMode(PIN_LED, OUTPUT);
  pinMode(PIN_AMP_SD, OUTPUT);
  digitalWrite(PIN_AMP_SD, LOW);
  digitalWrite(PIN_LED, LOW);
  setupMic();
  setupAmp();
  setupRadio();
}

void loop() {
  handleButtons();
  bool ptt = digitalRead(PIN_PTT) == LOW;
  if (ptt && !transmitting) startTx();
  if (!ptt && transmitting) stopTx();
  if (transmitting) {
    txFrame();
  } else {
    rxFrame();
  }
  updateLed();
}