#include <wx/wx.h>
#include <wx/dcbuffer.h>
#include <filesystem>
#include <iostream>
#include <fstream>
#include <string>
#include <vector>
#include <cmath>
#include <unordered_map>

using namespace std;
namespace fs = std::filesystem;

/**
 * Display an image using WxWidgets.
 * https://www.wxwidgets.org/
 */

/** Declarations*/
//! global variables

/*
 Block Struct stores the block sizes along with x and y co-ordinates of a block, when MODE 2 is used
*/
struct Block{
  int x;
  int y;
  int size;
};
vector<Block> blockList;

int g_mode;
double g_quantization;
double g_bitrate;
int height = 512;
int width = 512;

/**
 * Class that implements wxApp
 */
class MyApp : public wxApp {
 public:
  bool OnInit() override;
};

/**
 * Class that implements wxFrame.
 * This frame serves as the top level window for the program
 */
class MyFrame : public wxFrame {
 public:
  MyFrame(const wxString &title, string imagePath);

 private:
  void OnPaint(wxPaintEvent &event);
  void OnKeyDown(wxKeyEvent &event);

  wxImage inImage1;
  wxImage inImage2;

  bool showGridImage;
  wxScrolledWindow *scrolledWindow;
  int width;
  int height;
};

/** Utility function to read image data */
pair<unsigned char*, unsigned char*>readImageData(string imagePath, int width, int height);

/** Definitions */

/**
 * Init method for the app.
 * Here we process the command line arguments and
 * instantiate the frame.
 */
bool MyApp::OnInit() {
  wxInitAllImageHandlers();

  // deal with command line arguments here
  cout << "Number of command line arguments: " << wxApp::argc << endl;
  if (wxApp::argc != 5) {
    cerr << "The executable should be invoked with exactly one filepath "
            "argument. Example ./MyImageApplication '../../Lena_512_512.rgb'"
         << endl;
    exit(1);
  }
  cout << "First argument: " << wxApp::argv[0] << endl;
  cout << "Second argument: " << wxApp::argv[1] << endl; 
  cout << "Third argument (Mode): " << wxApp::argv[2] << endl;
  cout << "Fourth argument (Quantization): " << wxApp::argv[3] << endl;
  cout << "Fifth argument (Bit-Rate): " << wxApp::argv[4] << endl;
  string imagePath = wxApp::argv[1].ToStdString();

  // get filter mode
  wxApp::argv[2].ToInt(&g_mode);

  // get quantization value
  wxApp::argv[3].ToDouble(&g_quantization);

  // get bitrate value
  wxApp::argv[4].ToDouble(&g_bitrate);

  if(!(g_mode == 1 || g_mode == 2)){
    cout<<"Value of mode (M) can either be 1 or 2."<<endl;
    exit(1);
  }
  if(g_quantization != -1 && g_bitrate != -1){
    cout<<"Quantization value (Q) and Bitrate (R) cannot both be specified. Please specify only one of them."<<endl;
    exit(1);
  }
  if(g_quantization == -1 && g_bitrate == -1){
    cout<<"Please specify either the quantization value (Q) or the bitrate (R)."<<endl;
    exit(1);
  }



  MyFrame *frame = new MyFrame("Image Display", imagePath);
  frame->Show(true);

  // return true to continue, false to exit the application
  return true;
}

/* 
  OnKeyDown method is being used to flip the logic to display grids on the image //?
*/
void MyFrame::OnKeyDown(wxKeyEvent& event) {
  if (event.GetKeyCode() == 'B' || event.GetKeyCode() == 'b') {
    showGridImage = !showGridImage;
    // refresh the window to display image with new value
    scrolledWindow->Refresh();
  }
  event.Skip();
}
/**
 * Constructor for the MyFrame class.
 * Here we read the pixel data from the file and set up the scrollable window.
 */
MyFrame::MyFrame(const wxString &title, string imagePath)
    : wxFrame(NULL, wxID_ANY, title) {

  // Modify the height and width values here to read and display an image with
  // different dimensions.    
  width = 512;
  height = 512;
  showGridImage = false;

  auto [inData1,inData2] = readImageData(imagePath, width, height);

  // the last argument is static_data, if it is false, after this call the
  // pointer to the data is owned by the wxImage object, which will be
  // responsible for deleting it. So this means that you should not delete the
  // data yourself.
  inImage1.SetData(inData1, width, height, false);
  inImage2.SetData(inData2, width, height, false);

  // Set up the scrolled window as a child of this frame
  scrolledWindow = new wxScrolledWindow(this, wxID_ANY);
  scrolledWindow->SetScrollbars(10, 10, width, height);
  scrolledWindow->SetVirtualSize(width, height);

  // Bind the paint event to the OnPaint function of the scrolled window
  scrolledWindow->Bind(wxEVT_PAINT, &MyFrame::OnPaint, this);

  scrolledWindow->Bind(wxEVT_CHAR_HOOK, &MyFrame::OnKeyDown, this);

  // Set the frame size
  SetClientSize(width, height);

  // Set the frame background color
  SetBackgroundColour(*wxBLACK);
}


/**
 * The OnPaint handler that paints the UI.
 * Here we paint the image pixels into the scrollable window.
 */
void MyFrame::OnPaint(wxPaintEvent &event) {
  wxBufferedPaintDC dc(scrolledWindow);
  scrolledWindow->DoPrepareDC(dc);

  wxBitmap inImageBitmap;
  if(!showGridImage){
    inImageBitmap = wxBitmap(inImage1);
  }
  else{
    inImageBitmap = wxBitmap(inImage2);
  }
  dc.DrawBitmap(inImageBitmap, 0, 0, false);
}

/*
  get_block_variance calculates the variance of a given block of size nxn in the Y channel.
  This is used in MODE 2 to decide whether to split the block further or not.
*/
double get_block_variance(int x, int y, int size, vector<double>& YBuf){
  double sum = 0.0;
  double sum_square = 0.0;
  int total = size*size;


  for(int i = 0; i < size; i++){
    for(int j = 0; j < size; j++){
      int index = ((y+i) * width) + (x+j);
      sum += (double)YBuf[index];
      sum_square += YBuf[index] * YBuf[index];
    }
  }

  double mean = sum/total;
  return (sum_square/total) - pow(mean,2);
}
/*
  get_dct_table_of_size_n generates a 2D vector of size of nxn (n = 2,4,8,16,32) 
  These are the DCT values that are multiplied to the individual pixel values
*/
vector<vector<double>> get_dct_table_of_size_n(int n){

  vector<vector<double>> dct_table;
  dct_table.assign(n,vector<double>(n,0));

  for(int u = 0; u < n; u++){
    for(int x = 0; x < n; x++){
      dct_table[u][x] = cos(((2*x+1)*u*M_PI)/(double)(2*n));
    }
  }
  return dct_table;
}

/*
  Perform DCT on a given color block of size nxn using the DCT table values generated by get_dct_table_of_size_n
*/
void perform_dct(vector<vector<double>>& color_block, unordered_map<int,vector<vector<double>>>& dct_table_mapping, int n){
  vector<vector<double>> intermediate(n, vector<double>(n, 0.0));
  vector<vector<double>> temp(n, vector<double>(n, 0.0));
  
  double pass_scale = sqrt(2.0 / (double)n);

  // Pass 1: 1D DCT on Rows
  for (int x = 0; x < n; x++) {
    for (int u = 0; u < n; u++) {
      double sum = 0.0;
      for (int y = 0; y < n; y++) {
        sum += color_block[x][y] * dct_table_mapping[n][u][y];
      }
      double Cu = (u == 0) ? (1.0 / sqrt(2.0)) : 1.0;
      intermediate[x][u] = sum * Cu * pass_scale;
    }
  }

  // Pass 2: 1D DCT on Columns of the intermediate result
  for (int u = 0; u < n; u++) {
    for (int v = 0; v < n; v++) {
      double sum = 0.0;
      for (int x = 0; x < n; x++) {
        
        sum += intermediate[x][u] * dct_table_mapping[n][v][x];
      }
      double Cv = (v == 0) ? (1.0 / sqrt(2.0)) : 1.0;
      temp[v][u] = sum * Cv * pass_scale;
    }
  }

  // Copy result back to color_block
  color_block = temp;
}


/*
  Perform IDCT on a given color block of size nxn using the DCT table values generated by get_dct_table_of_size_n
*/
void perform_idct(vector<vector<double>>& color_block, unordered_map<int,vector<vector<double>>>& dct_table_mapping, int n){

  // temporary block to store the DCT values before copying them back to the original block
  vector<vector<double>> temp(n,vector<double>(n,0.0));

  for(int x = 0; x < n; x++){
    for(int y = 0; y < n; y++){

      double sum = 0.0;

      for(int u = 0; u < n; u++){
        for(int v = 0; v < n; v++){

          double Cu = 1;
          double Cv = 1;
          if(u == 0) {Cu = 1/sqrt(2);}
          if(v == 0) {Cv = 1/sqrt(2);}
          double pixel_val = color_block[u][v];
          sum += ((double) pixel_val * dct_table_mapping[n][u][x] * dct_table_mapping[n][v][y] * Cu * Cv);
        }
      }
      double scale = 2.0 / (double)(n);
      temp[x][y] = (scale * sum);
    }
  }

  for(int i = 0;i < n; i++){
    for(int j = 0;j < n; j++){
      color_block[i][j] = temp[i][j];
    }
  }

  return;
}

/*
  dct_encoder performs DCT on the Y, Cr and Cb buffers of the image and stores the DCT values in a binary file. 
  The DCT values are quantized by dividing them with a factor of 2^g_quantization and rounding them to the nearest integer.
*/
void dct_encoder_mode_1(vector<double>& YBuf, vector<double>& CrBuf, vector<double>& CbBuf, unordered_map<int,vector<vector<double>>>& dct_table_mapping){
  int n = 8;
  vector<int> YBuf_DCT(width*height,0);
  vector<int> CrBuf_DCT(width*height,0);
  vector<int> CbBuf_DCT(width*height,0);

  vector<vector<double>> Y_Block(n,vector<double>(n,0.0));
  vector<vector<double>> Cr_Block(n,vector<double>(n,0.0));
  vector<vector<double>> Cb_Block(n,vector<double>(n,0.0));

  for(int i = 0; i < height; i += 8){
    for(int  j= 0; j < width; j += 8){
      //map 1d to 2d
      for(int x = 0; x < n; x++){
        for(int y = 0;y < n; y++){
          int index = ((i+x) *width) + (y+j);
          Y_Block[x][y] = YBuf[index];
          Cr_Block[x][y] = CrBuf[index];
          Cb_Block[x][y] = CbBuf[index];
        }
      }
      // Perform DCT on the channel block
      perform_dct(Y_Block,dct_table_mapping,n);
      perform_dct(Cr_Block,dct_table_mapping,n);
      perform_dct(Cb_Block,dct_table_mapping,n);

      //map 2d to 1d
      for(int x = 0; x < n; x++){
        for(int y = 0; y < n; y++){
          int index = ((i+x) *width) + (y+j);
          YBuf_DCT[index] = round((Y_Block[x][y] / pow(2,g_quantization)));
          CrBuf_DCT[index] = round((Cr_Block[x][y] / pow(2,g_quantization)));
          CbBuf_DCT[index] = round((Cb_Block[x][y] / pow(2,g_quantization)));
        }
      }
    }
  }

  std::ofstream outFile("../InputImage.DCT", std::ios::binary);

  if(outFile.is_open()){
    outFile.write((char*)YBuf_DCT.data(), YBuf_DCT.size()*sizeof(int));
    outFile.write((char*)CrBuf_DCT.data(), CrBuf_DCT.size()*sizeof(int));
    outFile.write((char*)CbBuf_DCT.data(),CbBuf_DCT.size()*sizeof(int));
    outFile.close();
  }

  return;
}

/*
  dct_decoder_mode_1 reads the quantized DCT values from the binary file, dequantizes them by multiplying with 2^g_quantization and performs IDCT to reconstruct the Y, Cr and Cb buffers of the image.
*/
void dct_decoder_mode_1(vector<double>& YBuf, vector<double>& CrBuf, vector<double>& CbBuf, unordered_map<int,vector<vector<double>>>& dct_table_mapping){
  int n = 8;

  vector<int> YBuf_DCT(width * height,0);
  vector<int> CrBuf_DCT(width * height,0);
  vector<int> CbBuf_DCT(width * height,0);

  std::ifstream inFile("../InputImage.DCT", std::ios::binary);

  if(inFile.is_open()){
    inFile.read((char*)YBuf_DCT.data(), YBuf_DCT.size()*sizeof(int));
    inFile.read((char*)CrBuf_DCT.data(), CrBuf_DCT.size()*sizeof(int));
    inFile.read((char*)CbBuf_DCT.data(), CbBuf_DCT.size()*sizeof(int));
    inFile.close();
  }

  for(int i = 0; i < (height * width); i++){
    YBuf_DCT[i] *= pow(2, g_quantization);
    CbBuf_DCT[i] *= pow(2, g_quantization);
    CrBuf_DCT[i] *= pow(2, g_quantization);
  }

  vector<vector<double>> Y_Block(n, vector<double>(n,0.0));
  vector<vector<double>> Cr_Block(n, vector<double>(n,0.0));
  vector<vector<double>> Cb_Block(n, vector<double>(n,0.0));

  for(int i = 0; i < height; i += n){
    for(int j = 0; j < width; j += n){

      // map 1d to 2d
      for(int x = 0; x < n; x++){
        for(int y = 0; y < n; y++){
          int index = ((i + x) * width) + (j + y);

          Y_Block[x][y] = YBuf_DCT[index];
          Cb_Block[x][y] = CbBuf_DCT[index];
          Cr_Block[x][y] = CrBuf_DCT[index];
        }
      }

      // Perform IDCT on the channel block
      perform_idct(Y_Block, dct_table_mapping, n);
      perform_idct(Cr_Block, dct_table_mapping, n);
      perform_idct(Cb_Block, dct_table_mapping, n);

      // map 2d to 1d
      for(int x=0;x<n;x++){
        for(int y=0;y<n;y++){
          int index = (i+x)*width + (y+j);
          YBuf[index] = Y_Block[x][y] + 128;
          CrBuf[index] = Cr_Block[x][y];
          CbBuf[index] = Cb_Block[x][y];
        }
      }
    }
  }
}

/*
  get_mode_1_grid_image is a helper function for MODE 1, it generates a grid image with grid lines of size 8x8 to visualize the blocks on which DCT is performed in MODE 1.
*/
void get_mode_1_grid_image(unsigned char*& grid_reconstruct){
  int n = 8;
  for(int i = 0; i < height ; i += n){
    for(int j = 0; j < width; j += n){

      int index = (( i * width) + j) * 3;
      for(int k = index; k < index + (n*3); k++){
        grid_reconstruct[k] = (unsigned char)255;
      }

      int line_num = 0;
      int vertical_points = n;
      while(vertical_points > 0){
        grid_reconstruct[index + line_num] = (unsigned char)255;
        grid_reconstruct[index + line_num + 1] = (unsigned char)255;
        grid_reconstruct[index + line_num + 2] = (unsigned char)255;
        line_num += (512*3);
        vertical_points--;
      }
    }
  }
}
/*
  encode_dct_block is a helper function for MODE 2, it performs DCT on a given block of size nxn and writes the quantized DCT values to the output file.
*/
void encode_dct_block(int x, int y, int size, vector<double>& YBuf, vector<double>& CrBuf, vector<double>& CbBuf, unordered_map<int,vector<vector<double>>>& dct_table_mapping, std::ofstream& outFile){

  vector<vector<double>> Y_Block(size,vector<double>(size,0.0));
  vector<vector<double>> Cr_Block(size,vector<double>(size,0.0));
  vector<vector<double>> Cb_Block(size,vector<double>(size,0.0));

  // map 1d to 2d
  for(int i = 0; i < size; i++){
    for(int j = 0; j < size; j++){
      int index = ((y+i) * width) + (x+j);
      Y_Block[i][j] = YBuf[index];
      Cr_Block[i][j] = CrBuf[index];
      Cb_Block[i][j] = CbBuf[index];
    }
  }

  // Perform DCT on the channel block
  perform_dct(Y_Block,dct_table_mapping, size);
  perform_dct(Cr_Block,dct_table_mapping, size);
  perform_dct(Cb_Block,dct_table_mapping, size);

  // Write the quantized DCT values to the output file
  for(auto block : {Y_Block, Cr_Block, Cb_Block}){
    for(int i = 0; i < size; i++){
      for(int j = 0; j < size; j++){
        int val = (int)(block[i][j] / pow(2,g_quantization));
        outFile.write((char*)&val, sizeof(int));
      }
    }
  }
}

/*
  adaptive_compress_block is a recursive function that implements the logic for MODE 2. 
  It calculates the variance of the given block and if it is above a certain threshold, it splits the block into 4 smaller blocks and calls itself on those blocks. 
  If the variance is below the threshold, it calls encode_dct_block to perform DCT and write the values to the output file.
*/
void adaptive_compress_block(int x, int y, int size, vector<double>& YBuf, vector<double>& CrBuf, vector<double>& CbBuf, unordered_map<int,vector<vector<double>>>& dct_table_mapping, std::ofstream& outFile){
  
  double variance = get_block_variance(x,y,size, YBuf);

  if(variance > 300.0 && size>8){
    int half = size/2;
    adaptive_compress_block(x, y, half, YBuf, CrBuf, CbBuf, dct_table_mapping, outFile);
    adaptive_compress_block(x+half, y, half, YBuf, CrBuf, CbBuf, dct_table_mapping, outFile);
    adaptive_compress_block(x, y+half, half, YBuf, CrBuf, CbBuf, dct_table_mapping, outFile);
    adaptive_compress_block(x+half, y+half, half, YBuf, CrBuf, CbBuf, dct_table_mapping, outFile);
  }
  else{
    outFile.write((char*)&size, sizeof(int));
    encode_dct_block(x , y, size, YBuf, CrBuf, CbBuf, dct_table_mapping, outFile);
  }
}

/*
  dct_encoder_mode_2 implements the logic for MODE 2, it iterates through the image in blocks of 32x32 and calls adaptive_compress_block on each block to perform the adaptive compression.
*/
void dct_encoder_mode_2(vector<double>& YBuf, vector<double>& CrBuf, vector<double>& CbBuf, unordered_map<int,vector<vector<double>>>& dct_table_mapping){

  std::ofstream outFile("../InputImage.DCT", std::ios::binary);
  int max_block_size = 32;

  for(int i = 0; i < height; i += 32){
    for(int j = 0; j < width; j += 32){
      adaptive_compress_block(i , j, max_block_size, YBuf, CrBuf, CbBuf, dct_table_mapping, outFile);
    }
  }

  outFile.close();
}


/*
  decode_dct_block is a helper function for MODE 2, it reads the quantized DCT values of a given block from the input file, dequantizes them and performs IDCT to reconstruct the Y, Cr and Cb values of that block in the respective buffers.
*/
void decode_dct_block(int x, int y, int size, vector<double>& YBuf, vector<double>& CrBuf, vector<double>& CbBuf, unordered_map<int,vector<vector<double>>>& dct_table_mapping, std::ifstream& inFile){

  vector<vector<double>> Y_Block(size, vector<double>(size,0.0));
  vector<vector<double>> Cr_Block(size, vector<double>(size,0.0));
  vector<vector<double>> Cb_Block(size, vector<double>(size,0.0));

  // Read the quantized DCT values from the input file and dequantize them
  for(vector<vector<double>>* block: {&Y_Block, &Cr_Block, &Cb_Block}){
    for(int i = 0; i < size; i++){
      for(int j = 0; j < size; j++){
        int val;
        inFile.read((char*)&val,sizeof(int));
        (*block)[i][j] = (double)val*pow(2,g_quantization);
      }
    }
  }

  // Perform IDCT on the channel block
  perform_idct(Y_Block, dct_table_mapping, size);
  perform_idct(Cr_Block, dct_table_mapping, size);
  perform_idct(Cb_Block, dct_table_mapping, size);

  // Map the 2D block back to the respective buffers  
  for(int i = 0; i < size; i++){
    for(int j = 0; j < size; j++){
      int index = ((i + y) * width) + (x + j);
      YBuf[index] = Y_Block[i][j] + 128;
      CrBuf[index] = Cr_Block[i][j];
      CbBuf[index] = Cb_Block[i][j];
    }
  }
}

/*
  adaptive_decompress_block is a recursive function that decompresses a block of the image by reading its quantized DCT values from the input file, dequantizing them, and performing IDCT to reconstruct the Y, Cr and Cb values of that block in the respective buffers.
*/
void adaptive_decompress_block(int x, int y, int size, vector<double>& YBuf, vector<double>& CrBuf, vector<double>& CbBuf, unordered_map<int,vector<vector<double>>>& dct_table_mapping, std::ifstream& inFile){
  // Read the block size of the current block from the input file
  int n;
  // We store the current position of the file pointer before reading the block size, in case we need to split the block further and read the block sizes of the smaller blocks.
  std::streampos pos = inFile.tellg();
  if(!inFile.read((char*)&n, sizeof(int))){
    return;
  }
  
  if(n < size){
    // If the block size is smaller than the current block, it means that the current block was split further during compression and we need to read the 4 smaller blocks. 
    //So we move the file pointer back to the position before reading the block size and call adaptive_decompress_block on the 4 smaller blocks.
    inFile.seekg(pos);

    int half = size/2;

    adaptive_decompress_block(x, y, half, YBuf, CrBuf, CbBuf, dct_table_mapping, inFile);
    adaptive_decompress_block(x+half, y, half, YBuf, CrBuf, CbBuf, dct_table_mapping, inFile);
    adaptive_decompress_block(x, y+half, half, YBuf, CrBuf, CbBuf, dct_table_mapping, inFile);
    adaptive_decompress_block(x+half, y+half, half, YBuf, CrBuf, CbBuf, dct_table_mapping, inFile);
  }
  else{
    blockList.push_back({x, y, size});
    decode_dct_block(x, y, size, YBuf, CrBuf, CbBuf, dct_table_mapping, inFile);
  }
}

/*
  dct_decoder_mode_2 implements the logic for MODE 2, it iterates through the image in blocks of 32x32 and calls adaptive_decompress_block on each block to perform the adaptive decompression.
*/
void dct_decoder_mode_2(vector<double>& YBuf, vector<double>& CrBuf, vector<double>& CbBuf, unordered_map<int,vector<vector<double>>>& dct_table_mapping){
  std::ifstream inFile("../InputImage.DCT", std::ios::binary);

  int max_block_size = 32;
  for(int i = 0; i < height; i += max_block_size){
    for(int j = 0; j < width; j += max_block_size){
      adaptive_decompress_block(i, j, max_block_size, YBuf, CrBuf, CbBuf, dct_table_mapping,inFile);
    }
  }
  inFile.close();
}

/*
  get_mode_2_grid_image is a helper function for MODE 2, it generates a grid image with grid lines of variable sizes (2x2,4x4,8x8,16x16,32x32) to visualize the blocks on which DCT is performed in MODE 2.
*/
void get_mode_2_grid_image(unsigned char*& grid_reconstruct){
  for(auto block : blockList){
    int x = block.x;
    int y = block.y;
    int size = block.size;

    int index = ((y*width)+x)*3;
    int temp = 0;
    for(int k=index;k<index+(size*3);k++){
      grid_reconstruct[k] = (unsigned char)255;
    }
    int n=size;
    while(n>0){
      grid_reconstruct[(index+temp)] = (unsigned char)255;
      grid_reconstruct[(index+temp)+1] = (unsigned char)255;
      grid_reconstruct[(index+temp)+2] = (unsigned char)255;
      temp+=(512*3);
      n--;
    }
  }
}

/*
  Displays the progress of the program.
*/
void progress_bar(int progress){
  int bars = 30;
  int completed = (bars*progress)/100;
  cout<<'\r';
  for(int i=0;i<completed;i++){
    cout<<"=";
  }
  cout<<" "<<progress<<"%";
  cout<<flush;
}

/*
  get_bpp function calculates bit-rate input .dct file 
*/
double get_bpp(){
  system("gzip -f -k ../InputImage.DCT");

  if(filesystem::exists("../InputImage.DCT.gz")){
    auto size_in_bytes = filesystem::file_size("../InputImage.DCT.gz");
    return (double) (size_in_bytes * 8) / (width*height);
  }
  return 0.0;
}


/** Utility function to read image data */
pair<unsigned char*, unsigned char*> readImageData(string imagePath, int width, int height) {

  // Open the file in binary mode
  ifstream inputFile(imagePath, ios::binary);

  if (!inputFile.is_open()) {
    cerr << "Error Opening File for Reading" << endl;
    exit(1);
  }

  // Create and populate RGB buffers
  vector<char> Rbuf(width * height);
  vector<char> Gbuf(width * height);
  vector<char> Bbuf(width * height);

  /**
   * The input RGB file is formatted as RRRR.....GGGG....BBBB.
   * i.e the R values of all the pixels followed by the G values
   * of all the pixels followed by the B values of all pixels.
   * Hence we read the data in that order.
   */

  inputFile.read(Rbuf.data(), width * height);
  inputFile.read(Gbuf.data(), width * height);
  inputFile.read(Bbuf.data(), width * height);

  inputFile.close();

  /**
   * Allocate a buffer to store the pixel values
   * The data must be allocated with malloc(), NOT with operator new. wxWidgets
   * library requires this.
   */

  unsigned char *inData =
      (unsigned char *)malloc(width * height * 3 * sizeof(unsigned char));
      
  for (int i = 0; i < height * width; i++) {
    // We populate RGB values of each pixel in that order
    // RGB.RGB.RGB and so on for all pixels
    inData[3 * i] = Rbuf[i];
    inData[3 * i + 1] = Gbuf[i];
    inData[3 * i + 2] = Bbuf[i];
  }


  //Create and populate YCrCb buffers
  vector<double> YBuf(width * height);
  vector<double> CrBuf(width * height);
  vector<double> CbBuf(width *  height);

  for(int i=0;i<YBuf.size();i++){
    double r = (unsigned char) Rbuf[i];
    double g = (unsigned char) Gbuf[i];
    double b = (unsigned char) Bbuf[i];

    YBuf[i] = ((0.299*r + 0.587*g + 0.114*b)-128);
    CrBuf[i] = (0.5*r - 0.418688*g - 0.081312*b);
    CbBuf[i] = ( -0.168736*r - 0.331264*g + 0.5*b);
    
  }

  // Calculate NXN DCT table
  unordered_map<int,vector<vector<double>>> dct_table_mapping;
  for(int i=2;i<=32;i*=2){
    dct_table_mapping[i] = get_dct_table_of_size_n(i);
  }
  progress_bar(10);

  // Perform DCT on NxN block
  if (g_quantization == -1) {
    double low = 0.0;  
    double high = 10.0;
    double q_value = 10.0;

    for (int i = 0; i < 20; i++) {
        double mid = (low + high) / 2.0;
        g_quantization = mid;

        if (g_mode == 1) {
            dct_encoder_mode_1(YBuf, CrBuf, CbBuf, dct_table_mapping);
        } else {
            dct_encoder_mode_2(YBuf, CrBuf, CbBuf, dct_table_mapping);
        }

        double bpp = get_bpp();
        
        if (bpp <= g_bitrate) {
            q_value = mid;
            high = mid;
        } else {
            low = mid;
        }
    }
    g_quantization = q_value;
  }
  if(g_mode==1){
    dct_encoder_mode_1(YBuf, CrBuf, CbBuf,dct_table_mapping);
  }
  else{
    dct_encoder_mode_2(YBuf, CrBuf, CbBuf,dct_table_mapping);
  }
  progress_bar(45);

  // Perform IDCT 
  YBuf.assign(width * height, 0.0);
  CrBuf.assign(width * height, 0.0);
  CbBuf.assign(width * height, 0.0);

  if(g_mode==1){
    dct_decoder_mode_1(YBuf, CrBuf, CbBuf, dct_table_mapping);
  }
  else{
    dct_decoder_mode_2(YBuf, CrBuf, CbBuf, dct_table_mapping);
  }
  progress_bar(75);

  // Convert YCrCb back to RGB
  for(int i=0;i<Rbuf.size();i++){
    double r = YBuf[i] + 1.402*CrBuf[i];
    double g = YBuf[i]-0.344136*CbBuf[i]-0.714136*CrBuf[i];
    double b = YBuf[i] + 1.772*CbBuf[i];

    Rbuf[i] = (unsigned char)round(clamp(r,0.0,255.0));
    Gbuf[i] = (unsigned char)round(clamp(g,0.0,255.0));
    Bbuf[i] = (unsigned char)round(clamp(b,0.0,255.0)); 
  }

  // Allocate a buffer to store the pixel values of the reconstructed image
  unsigned char* reconstructed_data = (unsigned char*) malloc(height*width*3*sizeof(unsigned char));
  for(int i=0;i<height*width;i++){
    reconstructed_data[3*i] = Rbuf[i]; 
    reconstructed_data[3*i+1] = Gbuf[i]; 
    reconstructed_data[3*i+2] = Bbuf[i]; 
  }
  progress_bar(90);

  unsigned char* grid_reconstruct = (unsigned char*) malloc(height*width*3*sizeof(unsigned char));
  memcpy(grid_reconstruct,reconstructed_data, height*width*3*sizeof(unsigned char));

  if(g_mode==1){
    get_mode_1_grid_image(grid_reconstruct);
  }
  else{
    get_mode_2_grid_image(grid_reconstruct);
  }
  progress_bar(100);

  cout<<endl;
  if(g_bitrate!=-1){
    cout<<"Quantization value (Q): "<<g_quantization<<endl;
  }
  system("gzip -f -k ../InputImage.DCT");
  return {reconstructed_data, grid_reconstruct};

}
wxIMPLEMENT_APP(MyApp);
