#include <Arduino.h>
#include <driver/i2s.h>
#include <WiFi.h>
#include <esp_now.h>
#include "I2SOutput.h"
#include "EspNowTransport.h"
#include "OutputBuffer.h"
#include "config.h"
#include <SDCard.h>
#include <WAVFileWriter.h>
#include <RecordNewFile.h>

uint8_t macAddress[] ={0x64, 0xE8, 0x33, 0x84, 0xFF, 0x4C}; //xiao new//
//{0x84, 0xCC, 0xA8, 0x61, 0x1C , 0xCC} last saved ;//{0x84, 0xCC, 0xA8, 0x61, 0x1B, 0x34};// MAC Address of Transmitter {0x84, 0xCC, 0xA8, 0x61, 0x14, 0x60};
int sample_counter, counter=0, count=0, initial_val=0, channel=1;
bool rec_check=false;
unsigned long lastReceivedTime = 0;
const unsigned long receiveInterval = 10000; // Receive interval in milliseconds
unsigned long currentTime = millis();

// wait function, create wait until button is OFF. 
void wait_until_stopButton_push()
{
  while (gpio_get_level(GPIO_Stop_Button) == 0)
  {
    vTaskDelay(pdMS_TO_TICKS(100));
  }
  count=1;
}

void setup()
{
  Serial.begin(115200);
  setCpuFrequencyMhz(80);   //Set CPU frequency to 80 to decrease current consumption of overall system, default is 240Mhz 
  Serial.print("Receiver MAC Address:  ");
  Serial.println(WiFi.macAddress());
  pinMode(I2S_SPEAKER_SD_PIN, OUTPUT);  // Set Pin mode for LED
  pinMode(Recording_Start_Stop_Button , INPUT_PULLDOWN);  // Set Pin mode for Button
}

void loop()
{
 // Set Pin mode for Button
  pinMode(GPIO_Stop_Button, INPUT_PULLDOWN);
  // Mounting SDCard on /sdcard, setup SPI Pins for SD_Card
  new SDCard("/sdcard", PIN_NUM_MISO, PIN_NUM_MOSI, PIN_NUM_CLK, PIN_NUM_CS);
   //initialize the buffer to hold in comming data  
  OutputBuffer *m_output_buffer = new OutputBuffer(300 * 16);
  //initialize I2S Amplifier(MAX98357A) pins, I2S PORT 0.
  Output *m_output = new I2SOutput(I2S_NUM_0, i2s_speaker_pins);
  Transport *m_transport;
    // start off with i2S output running, setup I2S interface to output data on the speaker 
  m_output->start(SAMPLE_RATE);
  A: 
    // Make Object of EspNowTransport , set commuincation channel(ch)
  m_transport = new EspNowTransport(m_output_buffer,channel);
  m_transport->set_header(TRANSPORT_HEADER_SIZE,transport_header);

  // bring up WiFi
  WiFi.mode(WIFI_STA);
  WiFi.disconnect();

  // setup transport(set Encryption key, initialize ESP-Now protocol, Setup MAC Address)
  m_transport->begin();
  //Serial.println(" Outside While loop of buttons. begin function");
  esp_err_t result = esp_now_init();
  if (result != ESP_OK)
  {
    Serial.println("ESPNow Init Failed");
    vTaskDelay(pdMS_TO_TICKS(1000));
  }
  wait_until_stopButton_push(); // wait untill TX button is OFF. TX Button will ON, Transmision is initiated from receiver
  Serial.println("After waits");
  if(initial_val==0)
  {
    initial_val=1;
    channel= 6;
    // send channel 6 to transmitter, that channel becomes data transmission channel for transmitter and Receiver
    esp_err_t result = esp_now_send(macAddress, (uint8_t *) &channel,sizeof(channel));
    if (result != ESP_OK) 
    {
      Serial.printf("Failed to send: %s\n", esp_err_to_name(result));
    }
    delete m_transport;
    goto A;
  }
  
  int16_t *samples = reinterpret_cast<int16_t *>(malloc(sizeof(int16_t) * 128));
  // continue forever
  while (true)
  {
    //Start reception without Recording(REC button OFF)
    while (gpio_get_level(Recording_Start_Stop_Button)==0)
    {
      currentTime = millis();
      if (currentTime - lastReceivedTime >= receiveInterval)
        {
        vTaskDelay(pdMS_TO_TICKS(500));
        // It's been more than receiveInterval since last received data
        Serial.println("No data received in the last 10 seconds");
        vTaskDelay(pdMS_TO_TICKS(500));
        }
     
      // read from the output buffer (which should be getting filled by the transport)
      //Serial.println("\n No Recording \n");
      m_output_buffer->remove_samples(samples, 128);
      //Serial.print(m_output_buffer->to_string());
      //Serial.println(" ");
      // and send the samples to the speaker
      m_output->write(samples, 128);
      //Serial.println("Output:");
      //for (int i = 0; i < 128; i++)
      //{
       // Serial.print(samples[i]);
       // Serial.print(" ");
      //}
      //Serial.println();
    }

   //=========================================================== SD_Card Recording Code Start ======================================================
    
    RecordNewFile rf;  
    uint32_t filesize=0;
    rf.writeFile();
    // open the file on the sdcard
    FILE *fp = fopen(rf.sdarr, "wb");
    // create a new wave file writer
    WAVFileWriter *writerFile = new WAVFileWriter(fp, 16000);
   // Serial.println("Started Receiving");
    digitalWrite(I2S_SPEAKER_SD_PIN, HIGH);
    
   // unsigned long start_time = millis();
   //Start reception with Recording(REC button ON)
    while (gpio_get_level(Recording_Start_Stop_Button)==1)
   {
        currentTime = millis();
       if (currentTime - lastReceivedTime >= receiveInterval)
        {
         vTaskDelay(pdMS_TO_TICKS(500));
        // It's been more than receiveInterval since last received data
        Serial.println("No data received in the last 10 seconds");
         vTaskDelay(pdMS_TO_TICKS(500));
        }
     
     //Serial.println("\n With Recording \n");
     // read from the output buffer (which should be getting filled by the transport)
     m_output_buffer->remove_samples(samples, 128);
     // and send the samples to the speaker
     m_output->write(samples, 128);
     sample_counter=0;
     // Write samples to SD Card

     filesize=writerFile->write(samples, 128);
      if(filesize>max_filesize)
      {
       break;                   // Check the file Size during recording
      }
    }
   // Serial.println("End File");
    writerFile->finish();
    fclose(fp);
    digitalWrite(I2S_SPEAKER_SD_PIN, LOW);
   // Serial.println("Finished Receiving"); 

   //========================================================== SD_Card Recording Code End =============================================================
  
  }
  // nothing to do - the application is doing all the work
  vTaskDelay(pdMS_TO_TICKS(1000));
}

 



